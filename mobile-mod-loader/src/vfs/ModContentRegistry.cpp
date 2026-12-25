#include "ModContentRegistry.h"

#include "../mods/ModContent.h"
#include "../rewards/RewardComposer.h"
#include "../rewards/RewardScript.h"
#include "../rewards/StableRewardId.h"
#include "BaseGameFiles.h"
#include "../lua/LuaRedirect.h"
#include "../util/PathUtils.h"
#include "../util/Sha256.h"
#include "Log.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#if defined( _WIN32 )
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

namespace MobileModLoader
{
    namespace
    {
        unsigned long long Fnv1a( unsigned long long hash, const std::string& value )
        {
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                hash ^= static_cast< unsigned char >( value[ i ] );
                hash *= 1099511628211ULL;
            }
            return hash;
        }

        unsigned long long Fnv1a( unsigned long long hash, unsigned long long value )
        {
            for( int i = 0; i < 8; ++i )
            {
                hash ^= static_cast< unsigned char >( ( value >> ( i * 8 ) ) & 0xFF );
                hash *= 1099511628211ULL;
            }
            return hash;
        }

        const ModInfo* FindMod( const ModManager& mods, const std::string& fileName )
        {
            const std::vector< ModInfo >& list = mods.GetMods();
            for( std::size_t i = 0; i < list.size(); ++i )
            {
                if( PathUtils::ToLowerAscii( list[ i ].fileName ) ==
                    PathUtils::ToLowerAscii( fileName ) )
                {
                    return &list[ i ];
                }
            }
            return NULL;
        }

        struct FileStat
        {
            FileStat()
                : size( 0 ), mtime( 0 ), ctime( 0 ), inode( 0 ), ok( false )
            {
            }
            unsigned long long size;
            long long mtime;
            long long ctime;
            unsigned long long inode;
            bool ok;
        };

        FileStat StatFile( const std::string& path )
        {
            FileStat result;
#if defined( _WIN32 )
            struct _stat info;
            if( _stat( path.c_str(), &info ) != 0 )
            {
                return result;
            }
            result.size = static_cast< unsigned long long >( info.st_size );
            result.mtime = static_cast< long long >( info.st_mtime );
            result.ctime = static_cast< long long >( info.st_ctime );
            result.inode = static_cast< unsigned long long >( info.st_ino );
#else
            struct stat info;
            if( stat( path.c_str(), &info ) != 0 )
            {
                return result;
            }
            result.size = static_cast< unsigned long long >( info.st_size );
            result.mtime = static_cast< long long >( info.st_mtime );
            result.ctime = static_cast< long long >( info.st_ctime );
            result.inode = static_cast< unsigned long long >( info.st_ino );
#endif
            result.ok = true;
            return result;
        }

        std::string StampCacheKeyValues( const std::string& path,
                                         unsigned long long size,
                                         long long mtime, long long ctime,
                                         unsigned long long inode )
        {
            char buffer[ 256 ];
            std::snprintf( buffer, sizeof( buffer ), "%s|%llu|%lld|%lld|%llu",
                           path.c_str(), size, mtime, ctime, inode );
            return std::string( buffer );
        }

        std::string StampCacheKey( const std::string& path, const FileStat& st )
        {
            return StampCacheKeyValues( path, st.size, st.mtime, st.ctime,
                                        st.inode );
        }

        std::string ParentDirectory( const std::string& path )
        {
            const std::size_t pos = path.find_last_of( "/\\" );
            if( pos == std::string::npos )
            {
                return std::string( "." );
            }
            if( pos == 0 )
            {
                return path.substr( 0, 1 );
            }
            return path.substr( 0, pos );
        }

        const char* const kDigestCacheFileName = "ModDigestCache.txt";

        std::string DigestCachePathFor( const ModManager& mods )
        {
            const std::string settingsPath = mods.GetModSettingsPath();
            if( settingsPath.empty() )
            {
                return std::string();
            }
            return PathUtils::Join( ParentDirectory( settingsPath ),
                                    kDigestCacheFileName );
        }

        bool IsLowerHex64( const std::string& value )
        {
            if( value.size() != 64 )
            {
                return false;
            }
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                const char c = value[ i ];
                if( !( ( c >= '0' && c <= '9' ) ||
                       ( c >= 'a' && c <= 'f' ) ) )
                {
                    return false;
                }
            }
            return true;
        }

        bool ParseULL( const std::string& text, unsigned long long& value )
        {
            if( text.empty() )
            {
                return false;
            }
            char* end = NULL;
            errno = 0;
            const unsigned long long parsed =
                std::strtoull( text.c_str(), &end, 10 );
            if( errno != 0 || end == text.c_str() || *end != '\0' )
            {
                return false;
            }
            value = parsed;
            return true;
        }

        bool ParseLL( const std::string& text, long long& value )
        {
            if( text.empty() )
            {
                return false;
            }
            char* end = NULL;
            errno = 0;
            const long long parsed = std::strtoll( text.c_str(), &end, 10 );
            if( errno != 0 || end == text.c_str() || *end != '\0' )
            {
                return false;
            }
            value = parsed;
            return true;
        }

        bool SplitSixFields( const std::string& line, std::string& sha256,
                             std::string& size, std::string& mtime,
                             std::string& ctime, std::string& inode,
                             std::string& path )
        {
            std::string* fields[ 6 ] = {
                &sha256, &size, &mtime, &ctime, &inode, &path
            };
            std::size_t start = 0;
            for( int i = 0; i < 6; ++i )
            {
                std::size_t tab = line.find( '\t', start );
                if( i < 5 && tab == std::string::npos )
                {
                    return false;
                }
                if( i == 5 )
                {
                    *fields[ i ] = line.substr( start );
                }
                else
                {
                    *fields[ i ] = line.substr( start, tab - start );
                    start = tab + 1;
                }
            }
            return !path.empty();
        }
    }

    bool ArchiveStamp::operator==( const ArchiveStamp& other ) const
    {
        return path == other.path && size == other.size && mtime == other.mtime &&
               ctime == other.ctime && inode == other.inode && sha256 == other.sha256;
    }

    bool BuildInputs::operator==( const BuildInputs& other ) const
    {
        // Content identity only: revisions are diagnostics and are checked
        // separately for staleness. A failed save that is reverted must not
        // force a rebuild.
        if( orderedEnabledMods != other.orderedEnabledMods ||
            archives.size() != other.archives.size() )
        {
            return false;
        }
        for( std::size_t i = 0; i < archives.size(); ++i )
        {
            if( !( archives[ i ] == other.archives[ i ] ) )
            {
                return false;
            }
        }
        return true;
    }

    unsigned long long BuildInputs::Fingerprint() const
    {
        unsigned long long hash = 1469598103934665603ULL;
        for( std::size_t i = 0; i < orderedEnabledMods.size(); ++i )
        {
            hash = Fnv1a( hash, orderedEnabledMods[ i ] );
        }
        for( std::size_t i = 0; i < archives.size(); ++i )
        {
            hash = Fnv1a( hash, archives[ i ].path );
            hash = Fnv1a( hash, archives[ i ].size );
            hash = Fnv1a( hash, static_cast< unsigned long long >( archives[ i ].mtime ) );
            hash = Fnv1a( hash, static_cast< unsigned long long >( archives[ i ].ctime ) );
            hash = Fnv1a( hash, archives[ i ].inode );
            hash = Fnv1a( hash, archives[ i ].sha256 );
        }
        return hash;
    }

    ModContentRegistry& ModContentRegistry::GetInstance()
    {
        static ModContentRegistry instance;
        return instance;
    }

    ModContentRegistry::ModContentRegistry()
        : m_HasPublished( false ),
          m_ContentRevision( 0 ),
          m_DigestCacheLoaded( false ),
          m_DigestCacheDirty( false ),
          m_ForcedRehashScanGeneration( 0 ),
          m_RequestedGeneration( 0 ),
          m_WorkerStop( false ),
          m_HasPending( false ),
          m_CompletedGeneration( 0 ),
          m_CompletedResult( RefreshResult::Unchanged )
    {
    }

    ModContentRegistry::~ModContentRegistry()
    {
        // Supersede any in-flight build so it returns Stale at its next
        // checkpoint, then stop and join the worker.
        m_RequestedGeneration.fetch_add( 1 );
        {
            std::lock_guard< std::mutex > lock( m_WorkerMutex );
            m_WorkerStop = true;
            m_HasPending = false;
        }
        m_WorkerCv.notify_all();
        if( m_Worker.joinable() )
        {
            m_Worker.join();
        }
    }

    std::shared_ptr< const VfsSnapshot > ModContentRegistry::GetSnapshot() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Snapshot;
    }

    PublishedSnapshotState ModContentRegistry::GetPublishedSnapshotState() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        PublishedSnapshotState state;
        state.snapshot = m_Snapshot;
        state.contentRevision = m_ContentRevision.load();
        return state;
    }

    bool ModContentRegistry::IsRefreshInProgress() const
    {
        std::lock_guard< std::mutex > lock( m_WorkerMutex );
        return m_HasPending ||
               m_CompletedGeneration < m_RequestedGeneration.load();
    }

    std::shared_ptr< const Lua::ModRedirectMap >
    ModContentRegistry::GetRedirectMap() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_RedirectMap;
    }

    namespace
    {
        // Mod-relative path of a reward script inside the archive ("scripts/...").
        // Returns an empty string for entries outside CustomFiles/AdditionalFiles.
        std::string RewardVirtualPath( const std::string& archiveEntryPath )
        {
            std::string normalized;
            if( !PathUtils::NormalizeVirtualPath( archiveEntryPath, normalized ) )
            {
                return std::string();
            }
            std::size_t prefixLength = 0;
            if( PathUtils::StartsWithCaseInsensitive( normalized, "CustomFiles/" ) )
            {
                prefixLength = 12;
            }
            else if( PathUtils::StartsWithCaseInsensitive( normalized, "AdditionalFiles/" ) )
            {
                prefixLength = 16;
            }
            else
            {
                return std::string();
            }
            return PathUtils::ToLowerAscii( normalized.substr( prefixLength ) );
        }

        std::string CurrentGameRootKey()
        {
            const char* root = std::getenv( "SHAR_GAME_ROOT" );
            return ( root != NULL && root[ 0 ] != '\0' )
                ? std::string( root ) : std::string();
        }

        void CollectEnabledMods( ModManager& mods, std::vector< ModInfo >& out )
        {
            out.clear();
            const std::vector< std::string > effective = mods.GetEffectiveLoadOrder();
            for( std::size_t i = 0; i < effective.size(); ++i )
            {
                const ModInfo* info = FindMod( mods, effective[ i ] );
                if( info != NULL && info->enabled )
                {
                    out.push_back( *info );
                }
            }
            // Defensive: include enabled valid mods missing from the effective list.
            for( std::size_t i = 0; i < mods.GetMods().size(); ++i )
            {
                const ModInfo& info = mods.GetMods()[ i ];
                if( !info.enabled )
                {
                    continue;
                }
                bool present = false;
                for( std::size_t j = 0; j < out.size(); ++j )
                {
                    if( PathUtils::ToLowerAscii( out[ j ].fileName ) ==
                        PathUtils::ToLowerAscii( info.fileName ) )
                    {
                        present = true;
                        break;
                    }
                }
                if( !present )
                {
                    out.push_back( info );
                }
            }
        }

        BuildInputs CollectInputsFromMods(
            const std::vector< ModInfo >& enabled,
            unsigned long long settingsRevision,
            unsigned long long scanGeneration,
            bool forceRehash,
            std::map< std::string, std::string >& digestCache,
            bool& digestCacheDirty )
        {
            BuildInputs inputs;
            inputs.settingsRevision = settingsRevision;
            inputs.scanGeneration = scanGeneration;

            for( std::size_t i = 0; i < enabled.size(); ++i )
            {
                const ModInfo& info = enabled[ i ];
                inputs.orderedEnabledMods.push_back(
                    PathUtils::ToLowerAscii( info.fileName ) );

                const FileStat st = StatFile( info.archivePath );
                ArchiveStamp stamp;
                stamp.path = info.archivePath;
                stamp.size = st.size;
                stamp.mtime = st.mtime;
                stamp.ctime = st.ctime;
                stamp.inode = st.inode;

                const std::string cacheKey = StampCacheKey( stamp.path, st );
                const std::map< std::string, std::string >::const_iterator cached =
                    digestCache.find( cacheKey );
                if( !forceRehash && cached != digestCache.end() &&
                    IsLowerHex64( cached->second ) )
                {
                    stamp.sha256 = cached->second;
                }
                else
                {
                    std::string error;
                    if( Sha256::HashFile( stamp.path, stamp.sha256, error ) )
                    {
                        if( cached == digestCache.end() ||
                            cached->second != stamp.sha256 )
                        {
                            digestCache[ cacheKey ] = stamp.sha256;
                            digestCacheDirty = true;
                        }
                    }
                    else
                    {
                        Log::Error( "[MobileModLoader] %s", error.c_str() );
                    }
                }
                inputs.archives.push_back( stamp );
            }
            return inputs;
        }
    }

    BuildInputs ModContentRegistry::CollectInputs(
        ModManager& mods,
        std::map< std::string, std::string >& digestCache,
        bool forceRehash )
    {
        std::vector< ModInfo > enabled;
        CollectEnabledMods( mods, enabled );
        bool ignoredDirty = false;
        return CollectInputsFromMods( enabled,
                                      mods.GetSettingsRevision(),
                                      mods.GetScanGeneration(),
                                      forceRehash,
                                      digestCache,
                                      ignoredDirty );
    }

    ModContentRegistry::ActivationState ModContentRegistry::CaptureState( ModManager& mods )
    {
        ActivationState state;
        CollectEnabledMods( mods, state.mods );
        state.settingsRevision = mods.GetSettingsRevision();
        state.scanGeneration = mods.GetScanGeneration();
        state.scanForcesRehash = mods.GetScanForcesRehash();
        state.digestCachePath = DigestCachePathFor( mods );
        return state;
    }

    void ModContentRegistry::LoadDigestCacheIfNeeded( const std::string& path )
    {
        if( m_DigestCacheLoaded && m_DigestCacheLoadedPath == path )
        {
            return;
        }
        m_DigestCache.clear();
        m_DigestCacheLoadedPath = path;
        m_DigestCacheLoaded = true;
        m_DigestCacheDirty = false;
        if( path.empty() )
        {
            return;
        }

        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        if( !input.is_open() )
        {
            return;
        }
        std::string line;
        while( std::getline( input, line ) )
        {
            if( line.empty() || line[ 0 ] == '#' )
            {
                continue;
            }
            if( !line.empty() && line[ line.size() - 1 ] == '\r' )
            {
                line.erase( line.size() - 1 );
            }
            std::string sha256;
            std::string sizeText;
            std::string mtimeText;
            std::string ctimeText;
            std::string inodeText;
            std::string archivePath;
            if( !SplitSixFields( line, sha256, sizeText, mtimeText, ctimeText,
                                 inodeText, archivePath ) ||
                !IsLowerHex64( sha256 ) )
            {
                continue;
            }
            unsigned long long size = 0;
            long long mtime = 0;
            long long ctime = 0;
            unsigned long long inode = 0;
            if( !ParseULL( sizeText, size ) ||
                !ParseLL( mtimeText, mtime ) ||
                !ParseLL( ctimeText, ctime ) ||
                !ParseULL( inodeText, inode ) )
            {
                continue;
            }
            const std::string key = StampCacheKeyValues(
                archivePath, size, mtime, ctime, inode );
            if( m_DigestCache.find( key ) == m_DigestCache.end() )
            {
                m_DigestCache[ key ] = sha256;
            }
        }
    }

    void ModContentRegistry::SaveDigestCacheIfDirty()
    {
        if( !m_DigestCacheDirty || m_DigestCacheLoadedPath.empty() )
        {
            return;
        }
        const std::string path = m_DigestCacheLoadedPath;
        const std::string temporary = path + ".tmp";
        std::ofstream output( temporary.c_str(),
                              std::ios::out | std::ios::binary | std::ios::trunc );
        if( !output.is_open() )
        {
            m_DigestCacheDirty = false;
            return;
        }
        output << "# Mobile Mod Loader digest cache v1\n";
        // m_DigestCache is keyed by "<path>|<size>|<mtime>|<ctime>|<inode>"
        // and stores the SHA-256 as value. Rebuild the fields from key/value
        // pairs in a tab-separated line: sha256, size, mtime, ctime, inode, path.
        for( std::map< std::string, std::string >::const_iterator it =
                 m_DigestCache.begin(); it != m_DigestCache.end(); ++it )
        {
            const std::string& key = it->first;
            const std::size_t sep1 = key.rfind( '|' );
            const std::size_t sep2 = sep1 == std::string::npos
                ? std::string::npos : key.rfind( '|', sep1 - 1 );
            const std::size_t sep3 = sep2 == std::string::npos
                ? std::string::npos : key.rfind( '|', sep2 - 1 );
            const std::size_t sep4 = sep3 == std::string::npos
                ? std::string::npos : key.rfind( '|', sep3 - 1 );
            if( sep4 == std::string::npos )
            {
                continue;
            }
            const std::string archivePath = key.substr( 0, sep4 );
            const std::string sizeText = key.substr( sep4 + 1, sep3 - sep4 - 1 );
            const std::string mtimeText = key.substr( sep3 + 1, sep2 - sep3 - 1 );
            const std::string ctimeText = key.substr( sep2 + 1, sep1 - sep2 - 1 );
            const std::string inodeText = key.substr( sep1 + 1 );
            output << it->second << '\t' << sizeText << '\t' << mtimeText
                   << '\t' << ctimeText << '\t' << inodeText << '\t'
                   << archivePath << '\n';
        }
        output.close();
        if( !output )
        {
            std::remove( temporary.c_str() );
            m_DigestCacheDirty = false;
            return;
        }
#if defined( _WIN32 )
        std::remove( path.c_str() );
#endif
        if( std::rename( temporary.c_str(), path.c_str() ) != 0 )
        {
            std::remove( temporary.c_str() );
        }
        m_DigestCacheDirty = false;
    }

    void ModContentRegistry::ClearDigestCache()
    {
        std::lock_guard< std::mutex > lock( m_BuildMutex );
        m_DigestCache.clear();
        m_DigestCacheLoadedPath.clear();
        m_DigestCacheLoaded = false;
        m_DigestCacheDirty = false;
        m_ForcedRehashScanGeneration = 0;
    }

    RefreshResult ModContentRegistry::RefreshIfNeeded( ModManager& mods )
    {
        const ActivationState state = CaptureState( mods );
        return BuildState( state, false, &mods );
    }

    unsigned long long ModContentRegistry::BeginRefresh( ModManager& mods )
    {
        ActivationState state = CaptureState( mods );
        state.generation = m_RequestedGeneration.fetch_add( 1 ) + 1;

        {
            std::lock_guard< std::mutex > lock( m_WorkerMutex );
            if( !m_Worker.joinable() )
            {
                m_WorkerStop = false;
                m_Worker = std::thread( &ModContentRegistry::WorkerLoop, this );
            }
            // Only the newest request matters; older pending work is dropped.
            m_Pending = state;
            m_HasPending = true;
        }
        m_WorkerCv.notify_one();
        return state.generation;
    }

    bool ModContentRegistry::PollRefresh( unsigned long long generation, RefreshResult& result )
    {
        std::lock_guard< std::mutex > lock( m_WorkerMutex );
        if( generation == 0 )
        {
            result = RefreshResult::Stale;
            return true;
        }
        if( m_CompletedGeneration < generation )
        {
            return false;
        }
        result = ( m_CompletedGeneration == generation )
            ? m_CompletedResult
            : RefreshResult::Stale;
        return true;
    }

    void ModContentRegistry::WaitForIdle()
    {
        std::unique_lock< std::mutex > lock( m_WorkerMutex );
        m_IdleCv.wait( lock, [ this ]() {
            return !m_HasPending &&
                   m_CompletedGeneration >= m_RequestedGeneration.load();
        } );
    }

    void ModContentRegistry::WorkerLoop()
    {
        for( ;; )
        {
            ActivationState state;
            {
                std::unique_lock< std::mutex > lock( m_WorkerMutex );
                m_WorkerCv.wait( lock, [ this ]() {
                    return m_WorkerStop || m_HasPending;
                } );
                if( m_WorkerStop && !m_HasPending )
                {
                    return;
                }
                state = m_Pending;
                m_HasPending = false;
            }

            const RefreshResult result = BuildState( state, true, NULL );

            {
                std::lock_guard< std::mutex > lock( m_WorkerMutex );
                m_CompletedGeneration = state.generation;
                m_CompletedResult = result;
            }
            m_IdleCv.notify_all();
        }
    }

    RefreshResult ModContentRegistry::BuildState( const ActivationState& state,
                                                  bool checkGeneration,
                                                  const ModManager* liveMods )
    {
        const auto superseded = [ this, &state, checkGeneration ]() {
            return checkGeneration && state.generation != m_RequestedGeneration.load();
        };

        std::lock_guard< std::mutex > buildLock( m_BuildMutex );

        if( superseded() )
        {
            return RefreshResult::Stale;
        }

        LoadDigestCacheIfNeeded( state.digestCachePath );

        // Explicit "Actualizar" scans force one rehash per scan generation so
        // a content change that preserved size/mtime is still detected.
        // Automatic startup scans reuse the persistent digest cache whenever
        // the archive stat key is unchanged.
        const bool forceRehash =
            state.scanForcesRehash &&
            m_ForcedRehashScanGeneration != state.scanGeneration;
        const BuildInputs inputs = CollectInputsFromMods(
            state.mods, state.settingsRevision, state.scanGeneration,
            forceRehash, m_DigestCache, m_DigestCacheDirty );
        if( forceRehash )
        {
            m_ForcedRehashScanGeneration = state.scanGeneration;
        }
        SaveDigestCacheIfDirty();
        if( superseded() )
        {
            return RefreshResult::Stale;
        }

        {
            std::lock_guard< std::mutex > lock( m_Mutex );
            if( m_HasPublished && inputs == m_PublishedInputs )
            {
                // Content is identical: keep the diagnostics current so the
                // next call does not clear the digest cache again.
                m_PublishedInputs.settingsRevision = inputs.settingsRevision;
                m_PublishedInputs.scanGeneration = inputs.scanGeneration;
                return RefreshResult::Unchanged;
            }
        }

        VirtualFileSystem vfs;
        std::vector< ModContent > contents;
        std::shared_ptr< Lua::ModRedirectMap > redirects(
            new Lua::ModRedirectMap() );
        int priority = 0;
        for( std::size_t i = 0; i < state.mods.size(); ++i )
        {
            if( superseded() )
            {
                return RefreshResult::Stale;
            }
            const ModInfo& info = state.mods[ i ];
            ModContent content;
            std::string error;
            if( !ModContentLoader::Load( info, content, error ) )
            {
                std::lock_guard< std::mutex > lock( m_Mutex );
                m_LastBuildError = info.fileName + ": " + error;
                return RefreshResult::BuildFailed;
            }
            if( content.rewardScriptInfo.status == RewardScriptStatus::ReadError )
            {
                Log::Info( "[MobileModLoader] %s: %s", info.fileName.c_str(),
                           content.rewardScriptInfo.error.c_str() );
            }
            if( content.protectedMod )
            {
                // Never mount protected content: v0.7.0 does not decrypt it.
                Log::Info( "[MobileModLoader] %s: %s", info.fileName.c_str(),
                           content.protectionReason.c_str() );
                continue;
            }
            Lua::ModRedirectConfig redirectConfig;
            redirectConfig.modFileName = content.modFileName;
            redirectConfig.priority = priority; // same order as the VFS
            for( std::size_t r = 0; r < content.pathRedirects.size(); ++r )
            {
                redirectConfig.redirects.push_back(
                    std::make_pair( content.pathRedirects[ r ].gamePath,
                                    content.pathRedirects[ r ].targetPath ) );
            }
            for( std::size_t h = 0; h < content.pathHandlers.size(); ++h )
            {
                redirectConfig.handlers.push_back(
                    std::make_pair( content.pathHandlers[ h ].gamePath,
                                    content.pathHandlers[ h ].luaScript ) );
            }
            if( !redirectConfig.redirects.empty() ||
                !redirectConfig.handlers.empty() )
            {
                redirects->Add( redirectConfig );
            }
            contents.push_back( content );
            vfs.Mount( content, priority );
            ++priority;
        }

        // The synchronous path still notices a ModManager change made while
        // building; the worker never receives a live ModManager.
        if( liveMods != NULL &&
            ( liveMods->GetSettingsRevision() != inputs.settingsRevision ||
              liveMods->GetScanGeneration() != inputs.scanGeneration ) )
        {
            return RefreshResult::Stale;
        }

        std::shared_ptr< VfsSnapshot > snapshot( new VfsSnapshot() );
        std::string error;
        if( !snapshot->Build( vfs, contents, error ) )
        {
            std::lock_guard< std::mutex > lock( m_Mutex );
            m_LastBuildError = error;
            return RefreshResult::BuildFailed;
        }

        // Reward scripts replace scripts\missions\rewards.mfk (and e3rwrds.mfk
        // in E3 builds) wholesale. Compose every enabled mod's BindReward
        // entries over the original game script when it can be read, and never
        // publish a partial script that would drop the default skins/cars.
        {
            const char* rewardPaths[] = {
                "scripts/missions/rewards.mfk",
                "scripts/missions/e3rwrds.mfk"
            };
            std::vector< RewardStableIdentity > rewardIdentities;
            std::map< std::string, std::size_t > identityIndex;
            for( std::size_t pathIndex = 0;
                 pathIndex < sizeof( rewardPaths ) / sizeof( rewardPaths[ 0 ] );
                 ++pathIndex )
            {
                const std::string rewardPath = rewardPaths[ pathIndex ];
                struct RewardModScript
                {
                    std::string modFileName;
                    std::string internalName;
                    int priority;
                    std::string sourcePath;
                    std::string text;
                };
                std::vector< RewardModScript > modScripts;
                for( std::size_t i = 0; i < contents.size(); ++i )
                {
                    const ModContent& content = contents[ i ];
                    const ModScriptFile* selected = NULL;
                    for( std::size_t r = 0; r < content.rewardScripts.size(); ++r )
                    {
                        const ModScriptFile& script = content.rewardScripts[ r ];
                        if( RewardVirtualPath( script.archiveEntryPath ) != rewardPath )
                        {
                            continue;
                        }
                        if( selected == NULL ||
                            ModSourceRank( script.sourceRoot ) <
                                ModSourceRank( selected->sourceRoot ) )
                        {
                            selected = &script;
                        }
                    }
                    if( selected != NULL )
                    {
                        RewardModScript entry;
                        entry.modFileName = content.modFileName;
                        entry.internalName = content.internalName;
                        entry.priority = static_cast< int >( i );
                        entry.sourcePath = selected->archiveEntryPath;
                        entry.text = selected->text;
                        modScripts.push_back( entry );
                    }
                }
                if( modScripts.empty() )
                {
                    continue;
                }

                const std::string rootKey = CurrentGameRootKey();
                if( !m_BaseRewardFiles ||
                    m_BaseRewardRootKey != rootKey )
                {
                    m_BaseRewardFiles = CreateDefaultBaseGameFileSystem();
                    m_BaseRewardRootKey = rootKey;
                }
                std::string baseText;
                const bool hasBase = m_BaseRewardFiles &&
                    m_BaseRewardFiles->ReadFile( rewardPath, baseText );
                RewardComposer composer;
                if( hasBase )
                {
                    composer.SetBaseScript( baseText, "original game",
                                            RewardBaseOrigin::OriginalGame );
                }
                for( std::size_t i = 0; i < modScripts.size(); ++i )
                {
                    composer.AddModScript( modScripts[ i ].modFileName,
                                           modScripts[ i ].priority,
                                           modScripts[ i ].sourcePath,
                                           modScripts[ i ].text );
                }
                const RewardComposition composition = composer.Compose();
                if( composition.publishable )
                {
                    snapshot->SetGeneratedFile( rewardPath,
                                                composition.scriptText,
                                                "RewardsComposer" );
                    Log::Info( "[MobileModLoader] %s: composed %u mod "
                               "script(s) over %s base (%u bytes)",
                               rewardPath.c_str(),
                               static_cast< unsigned int >( modScripts.size() ),
                               hasBase ? "original" : "missing",
                               static_cast< unsigned int >(
                                   composition.scriptText.size() ) );

                    for( std::size_t w = 0;
                         w < composition.catalog.winners.size(); ++w )
                    {
                        const RewardCatalogEntry& winner =
                            composition.catalog.winners[ w ];
                        if( winner.command.kind !=
                                RewardCommand::Kind::BindReward ||
                            winner.command.questType != "forsale" )
                        {
                            continue;
                        }
                        const ModContent* owner = NULL;
                        for( std::size_t c = 0; c < contents.size(); ++c )
                        {
                            if( PathUtils::ToLowerAscii(
                                    contents[ c ].modFileName ) ==
                                PathUtils::ToLowerAscii( winner.sourceMod ) )
                            {
                                owner = &contents[ c ];
                                break;
                            }
                        }
                        if( owner == NULL )
                        {
                            continue;
                        }
                        std::string errorText;
                        std::string modIdentity;
                        if( !StableRewardIdFactory::ModIdentity(
                                owner->internalName, owner->modFileName,
                                modIdentity, errorText ) )
                        {
                            continue;
                        }
                        const RewardIdentity logical(
                            modIdentity, winner.command.name,
                            winner.command.rewardType, winner.command.level );
                        const StableRewardId stable =
                            StableRewardIdFactory::Create( logical, errorText );
                        if( !stable.IsValid() )
                        {
                            continue;
                        }
                        const std::string descriptor =
                            std::to_string( winner.command.level ) + "|" +
                            PathUtils::ToLowerAscii( winner.command.name ) + "|" +
                            PathUtils::ToLowerAscii( winner.command.rewardType );
                        if( identityIndex.find( descriptor ) != identityIndex.end() )
                        {
                            continue;
                        }
                        RewardStableIdentity entry;
                        entry.level = winner.command.level;
                        entry.name = winner.command.name;
                        entry.type = winner.command.rewardType;
                        entry.stableId = stable.GetValue();
                        entry.canonicalKey = stable.GetCanonicalKey();
                        identityIndex[ descriptor ] = rewardIdentities.size();
                        rewardIdentities.push_back( entry );
                    }
                }
                else
                {
                    const RewardModScript& rawWinner = modScripts.back();
                    RewardScript parsedRaw;
                    parsedRaw.Parse( rawWinner.text );
                    if( !hasBase &&
                        RewardComposer::IsSelfContained( parsedRaw ) )
                    {
                        Log::Info( "[MobileModLoader] %s: original base "
                                   "unavailable; keeping self-contained '%s'",
                                   rewardPath.c_str(),
                                   rawWinner.modFileName.c_str() );
                    }
                    else
                    {
                        snapshot->SuppressPath( rewardPath );
                        Log::Info( "[MobileModLoader] %s: suppressed "
                                   "'%s' (base %s, composed output not publishable)",
                                   rewardPath.c_str(),
                                   rawWinner.modFileName.c_str(),
                                   hasBase ? "present" : "missing" );
                    }
                }
            }
            snapshot->SetRewardIdentities( rewardIdentities );
        }

        if( superseded() )
        {
            return RefreshResult::Stale;
        }

        {
            std::lock_guard< std::mutex > lock( m_Mutex );
            if( superseded() )
            {
                return RefreshResult::Stale;
            }
            for( std::size_t i = 0; i < contents.size(); ++i )
            {
                m_RewardScriptInfo[ PathUtils::ToLowerAscii( contents[ i ].modFileName ) ] =
                    contents[ i ].rewardScriptInfo;
            }
            if( m_HasPublished && inputs == m_PublishedInputs )
            {
                m_PublishedInputs.settingsRevision = inputs.settingsRevision;
                m_PublishedInputs.scanGeneration = inputs.scanGeneration;
                return RefreshResult::Unchanged;
            }
            m_Snapshot = snapshot;
            m_RedirectMap = redirects;
            m_PublishedInputs = inputs;
            m_HasPublished = true;
            m_LastBuildError.clear();
            m_ContentRevision.fetch_add( 1 );
        }
        return RefreshResult::Published;
    }

    std::string ModContentRegistry::GetLastBuildError() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_LastBuildError;
    }

    std::map< std::string, RewardScriptInfo > ModContentRegistry::GetRewardScriptInfo() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_RewardScriptInfo;
    }

    BuildInputs ModContentRegistry::GetPublishedInputs() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_PublishedInputs;
    }

    unsigned long long ModContentRegistry::GetContentRevision() const
    {
        return m_ContentRevision.load();
    }
}
