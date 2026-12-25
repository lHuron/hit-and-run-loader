#include "BaseGameFiles.h"

#include "util/PathUtils.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <list>
#include <map>
#include <mutex>
#include <new>
#include <vector>

#if defined( _WIN32 )
#include <direct.h>
#include <sys/stat.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace MobileModLoader
{
    namespace
    {
        const unsigned int kRcfHeaderSize = 48;
        // radCFHeader includes the reserved word after its three fields, so
        // sizeof(radCFHeader) is 16 bytes in radcore.
        const unsigned int kRcfFileInfoSize = 16;
        const unsigned int kRcfEntrySize = 12;
        const unsigned int kMaxRcfEntries = 500000u;
        const unsigned int kReadChunkSize = 64u * 1024u;

        unsigned int ReadLe32( const unsigned char* p )
        {
            return static_cast< unsigned int >( p[ 0 ] ) |
                   ( static_cast< unsigned int >( p[ 1 ] ) << 8 ) |
                   ( static_cast< unsigned int >( p[ 2 ] ) << 16 ) |
                   ( static_cast< unsigned int >( p[ 3 ] ) << 24 );
        }

        // Same case-insensitive X31 hash used by radMakeCaseInsensitiveKey32
        // (radcore/inc/radkey.hpp), which is how cement entries are keyed.
        unsigned int RadCaseInsensitiveHash( const char* token )
        {
            unsigned int key = 0;
            while( *token )
            {
                const unsigned char raw =
                    static_cast< unsigned char >( *token );
                const unsigned int c = raw < 'a'
                    ? static_cast< unsigned int >( raw + 'a' - 'A' )
                    : static_cast< unsigned int >( raw );
                key = ( key << 5 ) - key + c;
                ++token;
            }
            return key;
        }

        bool NormalizeRelativePath( const std::string& path,
                                    std::string& normalized )
        {
            normalized.clear();
            if( path.empty() || path[ 0 ] == '/' || path[ 0 ] == '\\' )
            {
                return false;
            }
            for( std::size_t i = 0; i < path.size(); ++i )
            {
                const unsigned char c =
                    static_cast< unsigned char >( path[ i ] );
                if( c == 0 || c == ':' )
                {
                    return false;
                }
            }
            if( !PathUtils::NormalizeVirtualPath( path, normalized ) )
            {
                return false;
            }
            if( PathUtils::ToLowerAscii( normalized ) == "userdata" ||
                PathUtils::StartsWithCaseInsensitive( normalized, "userdata/" ) )
            {
                return false;
            }
            return true;
        }

        bool IsEndOfPath( const std::string& path, std::size_t position )
        {
            return position == path.size();
        }

        bool DeadlineReached(
            const std::chrono::steady_clock::time_point& start,
            unsigned int timeoutMs )
        {
            const std::chrono::steady_clock::time_point now =
                std::chrono::steady_clock::now();
            const unsigned long long elapsed =
                static_cast< unsigned long long >(
                    std::chrono::duration_cast< std::chrono::milliseconds >(
                        now - start ).count() );
            return elapsed >= static_cast< unsigned long long >( timeoutMs );
        }

        bool ReadDiskRange( const std::string& filePath,
                            unsigned long long offset,
                            unsigned long long size,
                            std::size_t maxFileSize,
                            std::string& contents,
                            const std::chrono::steady_clock::time_point& start,
                            unsigned int timeoutMs )
        {
            contents.clear();
            if( size > maxFileSize || size > static_cast< unsigned long long >(
                    std::string().max_size() ) )
            {
                return false;
            }
            if( DeadlineReached( start, timeoutMs ) )
            {
                return false;
            }

            struct stat info;
            if( stat( filePath.c_str(), &info ) != 0 ||
                !S_ISREG( info.st_mode ) )
            {
                return false;
            }
            const unsigned long long fileSize =
                static_cast< unsigned long long >( info.st_size );
            if( offset > fileSize || size > fileSize - offset )
            {
                return false;
            }
            if( size == 0 )
            {
                return true;
            }

            std::ifstream stream( filePath.c_str(),
                                  std::ios::in | std::ios::binary );
            if( !stream )
            {
                return false;
            }
            stream.seekg( static_cast< std::streamoff >( offset ),
                          std::ios::beg );
            if( !stream )
            {
                return false;
            }

            contents.resize( static_cast< std::size_t >( size ) );
            std::size_t done = 0;
            while( done < contents.size() )
            {
                if( DeadlineReached( start, timeoutMs ) )
                {
                    contents.clear();
                    return false;
                }
                const std::size_t remaining = contents.size() - done;
                const std::size_t chunk =
                    remaining < kReadChunkSize ? remaining : kReadChunkSize;
                stream.read( &contents[ done ],
                             static_cast< std::streamsize >( chunk ) );
                if( stream.gcount() != static_cast< std::streamsize >( chunk ) )
                {
                    contents.clear();
                    return false;
                }
                done += chunk;
            }
            return true;
        }
    }

    struct DirectoryBaseGameFileSystem::Impl
    {
        struct RcfEntry
        {
            unsigned int hash;
            unsigned int offset;
            unsigned int size;
        };

        struct RcfArchive
        {
            RcfArchive()
                : indexLoaded( false ), indexValid( false ), fileSize( 0 )
            {
            }

            std::string fileName; // base name inside the game root
            bool indexLoaded;
            bool indexValid;
            unsigned long long fileSize;
            std::vector< RcfEntry > entries;
        };

        struct CacheEntry
        {
            std::string key;
            std::string data;
        };

        struct RcfMatch
        {
            RcfMatch() : archiveIndex( 0 ), offset( 0 ), size( 0 ) {}

            std::size_t archiveIndex;
            unsigned int offset;
            unsigned int size;
        };

        struct LooseInfo
        {
            LooseInfo() : exists( false ), isDirectory( false ), size( 0 ) {}

            bool exists;
            bool isDirectory;
            unsigned long long size;
            std::string fullPath;
        };

        Impl( const std::string& root, const BaseGameFileLimits& limits )
            : gameRoot( root ),
              limits( limits ),
              archivesScanned( false ),
              cacheBytes( 0 )
        {
            while( gameRoot.size() > 1 &&
                   ( gameRoot[ gameRoot.size() - 1 ] == '/' ||
                     gameRoot[ gameRoot.size() - 1 ] == '\\' ) )
            {
                gameRoot.erase( gameRoot.size() - 1 );
            }
        }

        void EnsureArchivesScanned()
        {
            if( archivesScanned )
            {
                return;
            }
            archivesScanned = true;
            if( gameRoot.empty() )
            {
                return;
            }
#if defined( _WIN32 )
            // The Android/desktop-Linux targets use the POSIX branch. On
            // Windows only loose files are indexed.
#else
            DIR* dir = opendir( gameRoot.c_str() );
            if( dir == NULL )
            {
                return;
            }
            std::vector< std::string > names;
            struct dirent* item = NULL;
            while( ( item = readdir( dir ) ) != NULL )
            {
                const std::string name( item->d_name );
                if( name == "." || name == ".." ||
                    !PathUtils::EndsWithCaseInsensitive( name, ".rcf" ) )
                {
                    continue;
                }
                names.push_back( name );
            }
            closedir( dir );
            std::sort( names.begin(), names.end(),
                       []( const std::string& a, const std::string& b ) {
                           const std::string la =
                               PathUtils::ToLowerAscii( a );
                           const std::string lb =
                               PathUtils::ToLowerAscii( b );
                           return la != lb ? la < lb : a < b;
                       } );
            for( std::size_t i = 0; i < names.size(); ++i )
            {
                RcfArchive archive;
                archive.fileName = names[ i ];
                archives.push_back( archive );
            }
#endif
        }

        void LoadRcfIndex( RcfArchive& archive )
        {
            if( archive.indexLoaded )
            {
                return;
            }
            archive.indexLoaded = true;
            archive.indexValid = false;
            const std::string path = PathUtils::Join( gameRoot, archive.fileName );
            struct stat info;
            if( stat( path.c_str(), &info ) != 0 ||
                !S_ISREG( info.st_mode ) ||
                static_cast< unsigned long long >( info.st_size ) <
                    kRcfHeaderSize )
            {
                return;
            }
            archive.fileSize =
                static_cast< unsigned long long >( info.st_size );

            std::ifstream stream( path.c_str(),
                                  std::ios::in | std::ios::binary );
            if( !stream )
            {
                return;
            }
            unsigned char infoBytes[ kRcfHeaderSize ];
            stream.read( reinterpret_cast< char* >( infoBytes ),
                         kRcfHeaderSize );
            if( stream.gcount() != static_cast< std::streamsize >(
                    kRcfHeaderSize ) )
            {
                return;
            }
            if( std::memcmp( infoBytes, "RADCORE CEMENT LIBRARY", 22 ) != 0 ||
                infoBytes[ 22 ] != 0 ||
                infoBytes[ 32 ] != 1 || // major
                infoBytes[ 33 ] != 2 || // minor
                infoBytes[ 34 ] != 0 || // little endian only
                infoBytes[ 35 ] == 0 )  // valid flag
            {
                return;
            }
            const unsigned int headerStart = ReadLe32( &infoBytes[ 44 ] );
            if( static_cast< unsigned long long >( headerStart ) +
                    kRcfFileInfoSize > archive.fileSize )
            {
                return;
            }

            stream.seekg( static_cast< std::streamoff >( headerStart ),
                          std::ios::beg );
            unsigned char header[ kRcfFileInfoSize ];
            stream.read( reinterpret_cast< char* >( header ),
                         kRcfFileInfoSize );
            if( stream.gcount() != static_cast< std::streamsize >(
                    kRcfFileInfoSize ) )
            {
                return;
            }
            const unsigned int numFiles = ReadLe32( &header[ 0 ] );
            if( numFiles > kMaxRcfEntries )
            {
                return;
            }
            const unsigned long long entriesBytes =
                static_cast< unsigned long long >( numFiles ) * kRcfEntrySize;
            const unsigned long long entriesStart =
                static_cast< unsigned long long >( headerStart ) +
                kRcfFileInfoSize;
            if( entriesStart + entriesBytes > archive.fileSize )
            {
                return;
            }
            std::vector< unsigned char > raw(
                static_cast< std::size_t >( entriesBytes ) );
            if( entriesBytes > 0 )
            {
                stream.read( reinterpret_cast< char* >( &raw[ 0 ] ),
                             static_cast< std::streamsize >( entriesBytes ) );
                if( stream.gcount() != static_cast< std::streamsize >(
                        entriesBytes ) )
                {
                    return;
                }
            }
            archive.entries.reserve( numFiles );
            for( unsigned int i = 0; i < numFiles; ++i )
            {
                RcfEntry entry;
                const unsigned char* p = &raw[ i * kRcfEntrySize ];
                entry.hash = ReadLe32( p );
                entry.offset = ReadLe32( p + 4 );
                entry.size = ReadLe32( p + 8 );
                archive.entries.push_back( entry );
            }
            archive.indexValid = true;
        }

        static bool FindRcfEntry( const RcfArchive& archive,
                                  unsigned int hash,
                                  RcfEntry& out )
        {
            // Mirrors radCFHeader::FindFile (binary search over sorted hashes).
            if( archive.entries.empty() )
            {
                return false;
            }
            unsigned int low = 0;
            unsigned int high =
                static_cast< unsigned int >( archive.entries.size() );
            while( low <= high )
            {
                const unsigned int mid = ( low >> 1 ) + ( high >> 1 ) +
                    ( ( low & 1u ) && ( high & 1u ) ? 1u : 0u );
                if( mid >= archive.entries.size() )
                {
                    break;
                }
                const RcfEntry& entry = archive.entries[ mid ];
                if( entry.hash == hash )
                {
                    out = entry;
                    return true;
                }
                if( entry.hash < hash )
                {
                    low = mid + 1;
                }
                else
                {
                    if( mid == 0 )
                    {
                        break;
                    }
                    high = mid - 1;
                }
            }
            return false;
        }

        void FindRcf( const std::string& normalized, RcfMatch& match,
                      bool& found,
                      const std::chrono::steady_clock::time_point* start,
                      unsigned int timeoutMs )
        {
            found = false;
            EnsureArchivesScanned();
            if( archives.empty() )
            {
                return;
            }

            // RAD's drive receives names with '\\' separators and the cement
            // tool hashed those names; also accept the '/' form in case a
            // library was built from forward-slash paths.
            std::string backslash = normalized;
            std::string forward = normalized;
            for( std::size_t i = 0; i < backslash.size(); ++i )
            {
                if( backslash[ i ] == '/' )
                {
                    backslash[ i ] = '\\';
                }
            }
            const unsigned int hashes[ 2 ] = {
                RadCaseInsensitiveHash( backslash.c_str() ),
                RadCaseInsensitiveHash( forward.c_str() )
            };
            const unsigned int hashCount =
                hashes[ 0 ] == hashes[ 1 ] ? 1u : 2u;

            for( std::size_t i = 0; i < archives.size(); ++i )
            {
                if( start != NULL && DeadlineReached( *start, timeoutMs ) )
                {
                    return;
                }
                RcfArchive& archive = archives[ i ];
                LoadRcfIndex( archive );
                if( !archive.indexValid )
                {
                    continue;
                }
                for( unsigned int h = 0; h < hashCount; ++h )
                {
                    RcfEntry entry;
                    if( !FindRcfEntry( archive, hashes[ h ], entry ) )
                    {
                        continue;
                    }
                    if( entry.offset > archive.fileSize ||
                        entry.size > archive.fileSize - entry.offset ||
                        entry.size > limits.maxFileSize )
                    {
                        continue;
                    }
                    match.archiveIndex = i;
                    match.offset = entry.offset;
                    match.size = entry.size;
                    found = true;
                    return;
                }
            }
        }

        bool ResolveLoose( const std::string& normalized,
                           LooseInfo& result )
        {
            result = LooseInfo();
            if( gameRoot.empty() )
            {
                return false;
            }
            std::string current = gameRoot;
            std::size_t position = 0;
            while( position < normalized.size() )
            {
                const std::size_t slash = normalized.find( '/', position );
                const std::string component = slash == std::string::npos
                    ? normalized.substr( position )
                    : normalized.substr( position, slash - position );
                if( component.empty() || component == "." ||
                    component == ".." )
                {
                    return false;
                }

                const std::string exact = current + "/" + component;
                struct stat info;
                if( stat( exact.c_str(), &info ) == 0 )
                {
                    current = exact;
                }
                else
                {
                    std::string matched;
                    if( !FindChildIgnoreCase( current, component, matched ) )
                    {
                        return false;
                    }
                    current = current + "/" + matched;
                }
                if( slash == std::string::npos ||
                    IsEndOfPath( normalized, slash ) )
                {
                    break;
                }
                position = slash + 1;
            }

            struct stat info;
            if( stat( current.c_str(), &info ) != 0 )
            {
                return false;
            }
            result.exists = true;
            result.isDirectory = S_ISDIR( info.st_mode );
            result.fullPath = current;
            if( !result.isDirectory && S_ISREG( info.st_mode ) )
            {
                result.size = static_cast< unsigned long long >( info.st_size );
            }
            return true;
        }

        static bool FindChildIgnoreCase( const std::string& directory,
                                         const std::string& component,
                                         std::string& matched )
        {
            matched.clear();
#if defined( _WIN32 )
            (void)directory;
            (void)component;
            return false;
#else
            DIR* dir = opendir( directory.c_str() );
            if( dir == NULL )
            {
                return false;
            }
            const std::string wanted = PathUtils::ToLowerAscii( component );
            bool found = false;
            std::string best;
            struct dirent* item = NULL;
            while( ( item = readdir( dir ) ) != NULL )
            {
                const std::string name( item->d_name );
                if( name == "." || name == ".." )
                {
                    continue;
                }
                if( PathUtils::ToLowerAscii( name ) != wanted )
                {
                    continue;
                }
                if( !found || name < best )
                {
                    best = name;
                    found = true;
                }
            }
            closedir( dir );
            if( found )
            {
                matched = best;
            }
            return found;
#endif
        }

        bool ListLooseDirectory(
            const std::string& normalized,
            std::vector< std::pair< std::string, bool > >& entries )
        {
            entries.clear();
            LooseInfo loose;
            if( !ResolveLoose( normalized, loose ) ||
                !loose.exists || !loose.isDirectory )
            {
                return false;
            }
#if defined( _WIN32 )
            (void)loose;
            return false;
#else
            DIR* dir = opendir( loose.fullPath.c_str() );
            if( dir == NULL )
            {
                return false;
            }
            std::vector< std::pair< std::string, bool > > found;
            struct dirent* item = NULL;
            while( ( item = readdir( dir ) ) != NULL )
            {
                const std::string name( item->d_name );
                if( name == "." || name == ".." )
                {
                    continue;
                }
                struct stat info;
                if( stat( PathUtils::Join( loose.fullPath, name ).c_str(),
                          &info ) != 0 )
                {
                    continue;
                }
                found.push_back( std::make_pair(
                    name, S_ISDIR( info.st_mode ) != 0 ) );
            }
            closedir( dir );
            std::sort( found.begin(), found.end(),
                       []( const std::pair< std::string, bool >& a,
                           const std::pair< std::string, bool >& b ) {
                           const std::string la =
                               PathUtils::ToLowerAscii( a.first );
                           const std::string lb =
                               PathUtils::ToLowerAscii( b.first );
                           return la != lb ? la < lb : a.first < b.first;
                       } );
            entries.swap( found );
            return true;
#endif
        }

        bool GetCached( const std::string& key, std::string& contents )
        {
            std::map< std::string, std::list< CacheEntry >::iterator >::iterator
                it = cacheIndex.find( key );
            if( it == cacheIndex.end() )
            {
                return false;
            }
            cache.splice( cache.begin(), cache, it->second );
            it->second = cache.begin();
            contents = it->second->data;
            return true;
        }

        void PutCached( const std::string& key, const std::string& contents )
        {
            if( limits.maxCacheEntries == 0 ||
                limits.maxCacheBytes == 0 ||
                contents.size() > limits.maxCacheEntryBytes ||
                contents.size() > limits.maxCacheBytes )
            {
                return;
            }
            std::map< std::string, std::list< CacheEntry >::iterator >::iterator
                it = cacheIndex.find( key );
            if( it != cacheIndex.end() )
            {
                cacheBytes -= it->second->data.size();
                cache.erase( it->second );
                cacheIndex.erase( it );
            }
            CacheEntry entry;
            entry.key = key;
            entry.data = contents;
            cache.push_front( entry );
            cacheIndex[ key ] = cache.begin();
            cacheBytes += contents.size();
            while( !cache.empty() &&
                   ( cacheBytes > limits.maxCacheBytes ||
                     cache.size() > limits.maxCacheEntries ) )
            {
                std::list< CacheEntry >::iterator last = cache.end();
                --last;
                cacheBytes -= last->data.size();
                cacheIndex.erase( last->key );
                cache.erase( last );
            }
        }

        std::string gameRoot;
        BaseGameFileLimits limits;
        std::mutex mutex;
        bool archivesScanned;
        std::vector< RcfArchive > archives;
        std::list< CacheEntry > cache;
        std::map< std::string, std::list< CacheEntry >::iterator > cacheIndex;
        std::size_t cacheBytes;
    };

    DirectoryBaseGameFileSystem::DirectoryBaseGameFileSystem(
        const std::string& gameRoot,
        const BaseGameFileLimits& limits )
        : m_Impl( new Impl( gameRoot, limits ) )
    {
    }

    DirectoryBaseGameFileSystem::~DirectoryBaseGameFileSystem()
    {
        delete m_Impl;
        m_Impl = NULL;
    }

    const std::string& DirectoryBaseGameFileSystem::GetRoot() const
    {
        return m_Impl->gameRoot;
    }

    bool DirectoryBaseGameFileSystem::Exists( const std::string& path,
                                              bool& isDirectory )
    {
        isDirectory = false;
        std::string normalized;
        if( !NormalizeRelativePath( path, normalized ) )
        {
            return false;
        }
        std::lock_guard< std::mutex > lock( m_Impl->mutex );
        Impl::LooseInfo loose;
        if( m_Impl->ResolveLoose( normalized, loose ) )
        {
            isDirectory = loose.isDirectory;
            return true;
        }
        Impl::RcfMatch match;
        bool found = false;
        m_Impl->FindRcf( normalized, match, found, NULL, 0 );
        if( found )
        {
            isDirectory = false;
            return true;
        }
        return false;
    }

    bool DirectoryBaseGameFileSystem::ReadFile( const std::string& path,
                                                std::string& contents )
    {
        contents.clear();
        std::string normalized;
        if( !NormalizeRelativePath( path, normalized ) )
        {
            return false;
        }
        const std::chrono::steady_clock::time_point start =
            std::chrono::steady_clock::now();

        std::lock_guard< std::mutex > lock( m_Impl->mutex );
        const std::string key = PathUtils::ToLowerAscii( normalized );
        if( m_Impl->GetCached( key, contents ) )
        {
            return true;
        }

        Impl::LooseInfo loose;
        if( m_Impl->ResolveLoose( normalized, loose ) )
        {
            if( !loose.exists || loose.isDirectory ||
                loose.size > m_Impl->limits.maxFileSize )
            {
                return false;
            }
            if( !ReadDiskRange( loose.fullPath, 0, loose.size,
                                m_Impl->limits.maxFileSize, contents, start,
                                m_Impl->limits.timeoutMs ) )
            {
                return false;
            }
            m_Impl->PutCached( key, contents );
            return true;
        }

        Impl::RcfMatch match;
        bool found = false;
        m_Impl->FindRcf( normalized, match, found, &start,
                         m_Impl->limits.timeoutMs );
        if( !found )
        {
            return false;
        }
        const Impl::RcfArchive& archive =
            m_Impl->archives[ match.archiveIndex ];
        const std::string archivePath =
            PathUtils::Join( m_Impl->gameRoot, archive.fileName );
        if( !ReadDiskRange( archivePath, match.offset, match.size,
                            m_Impl->limits.maxFileSize, contents, start,
                            m_Impl->limits.timeoutMs ) )
        {
            return false;
        }
        m_Impl->PutCached( key, contents );
        return true;
    }

    bool DirectoryBaseGameFileSystem::GetDirectoryEntries(
        const std::string& path,
        std::vector< std::pair< std::string, bool > >& entries )
    {
        entries.clear();
        std::string normalized;
        if( !NormalizeRelativePath( path, normalized ) )
        {
            return false;
        }
        std::lock_guard< std::mutex > lock( m_Impl->mutex );
        return m_Impl->ListLooseDirectory( normalized, entries );
    }

    std::shared_ptr< BaseGameFileSystem > CreateDefaultBaseGameFileSystem()
    {
        std::string root;
        const char* gameRoot = std::getenv( "SHAR_GAME_ROOT" );
        if( gameRoot != NULL && gameRoot[ 0 ] != '\0' )
        {
            root = gameRoot;
        }
        else
        {
            char buffer[ 4096 ];
#if defined( _WIN32 )
            if( _getcwd( buffer, sizeof( buffer ) ) != NULL )
#else
            if( getcwd( buffer, sizeof( buffer ) ) != NULL )
#endif
            {
                root = buffer;
            }
        }
        if( root.empty() )
        {
            return std::shared_ptr< BaseGameFileSystem >();
        }
        return std::shared_ptr< BaseGameFileSystem >(
            new DirectoryBaseGameFileSystem( root ) );
    }

    std::shared_ptr< BaseGameFileSystem > GetCachedDefaultBaseGameFileSystem()
    {
        std::string root;
        const char* gameRoot = std::getenv( "SHAR_GAME_ROOT" );
        if( gameRoot != NULL && gameRoot[ 0 ] != '\0' )
        {
            root = gameRoot;
        }
        else
        {
            char buffer[ 4096 ];
#if defined( _WIN32 )
            if( _getcwd( buffer, sizeof( buffer ) ) != NULL )
#else
            if( getcwd( buffer, sizeof( buffer ) ) != NULL )
#endif
            {
                root = buffer;
            }
        }
        if( root.empty() )
        {
            return std::shared_ptr< BaseGameFileSystem >();
        }
        while( root.size() > 1 &&
               ( root[ root.size() - 1 ] == '/' ||
                 root[ root.size() - 1 ] == '\\' ) )
        {
            root.erase( root.size() - 1 );
        }

        static std::mutex cacheMutex;
        static std::string cachedRoot;
        static std::shared_ptr< BaseGameFileSystem > cachedSystem;
        std::lock_guard< std::mutex > lock( cacheMutex );
        if( !cachedSystem || cachedRoot != root )
        {
            cachedSystem = CreateDefaultBaseGameFileSystem();
            cachedRoot = root;
        }
        return cachedSystem;
    }
}
