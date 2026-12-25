#include "LuaFileSystem.h"

#include "util/PathUtils.h"
#include "vfs/BaseGameFiles.h"
#include "vfs/VfsSnapshot.h"

#include <set>
#include <vector>

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            // Upper bound for one Lua ReadFile (matches the loader's INI cap
            // philosophy but allows P3D-sized resources).
            const std::size_t kMaxReadSize = 64u * 1024u * 1024u;

            bool StartsWith( const std::string& value, const char* prefix )
            {
                const std::string lower = PathUtils::ToLowerAscii( value );
                return lower.compare( 0, std::char_traits< char >::length( prefix ),
                                      prefix ) == 0;
            }
        }

        VfsLuaFileSystem::VfsLuaFileSystem(
            const std::shared_ptr< const VfsSnapshot >& snapshot,
            const std::shared_ptr< BaseGameFileSystem >& baseFiles )
            : m_Snapshot( snapshot ),
              m_BaseFiles( baseFiles )
        {
        }

        bool VfsLuaFileSystem::Normalize( const std::string& path,
                                          std::string& modFileName,
                                          std::string& normalized ) const
        {
            modFileName.clear();
            normalized.clear();

            std::string value = path;
            for ( std::size_t i = 0; i < value.size(); ++i )
            {
                if( value[ i ] == '\\' )
                {
                    value[ i ] = '/';
                }
            }

            if( StartsWith( value, "/gamedata/" ) )
            {
                value.erase( 0, 10 );
            }
            else if( StartsWith( value, "/mods/" ) || StartsWith( value, "/mods" ) )
            {
                std::string rest = value.substr(
                    StartsWith( value, "/mods/" ) ? 6 : 5 );
                while( !rest.empty() && rest[ 0 ] == '/' )
                {
                    rest.erase( 0, 1 );
                }
                const std::size_t slash = rest.find( '/' );
                modFileName = slash == std::string::npos ? rest
                                                        : rest.substr( 0, slash );
                const std::string entry = slash == std::string::npos
                    ? std::string() : rest.substr( slash + 1 );
                if( modFileName.empty() )
                {
                    return false;
                }
                // Accept the archive file name, its stem or its Meta.ini
                // InternalName as the /Mods/ namespace (GetMainMod() returns
                // the internal name, GetModPath() returns the file name).
                if( m_Snapshot )
                {
                    const std::string wanted =
                        PathUtils::ToLowerAscii( modFileName );
                    const std::vector< ModContent >& contents =
                        m_Snapshot->GetContents();
                    for( std::size_t i = 0; i < contents.size(); ++i )
                    {
                        const ModContent& content = contents[ i ];
                        if( wanted == PathUtils::ToLowerAscii(
                                          content.modFileName ) ||
                            wanted == PathUtils::ToLowerAscii(
                                          PathUtils::Stem(
                                              content.modFileName ) ) ||
                            ( !content.internalName.empty() &&
                              wanted == PathUtils::ToLowerAscii(
                                            content.internalName ) ) )
                        {
                            modFileName = content.modFileName;
                            break;
                        }
                    }
                }
                if( entry.empty() )
                {
                    return true; // mod root
                }
                return PathUtils::NormalizeVirtualPath( entry, normalized );
            }
            else if( !value.empty() && value[ 0 ] == '/' )
            {
                value.erase( 0, 1 );
            }

            // Saved games are not exposed to mods.
            if( StartsWith( value, "userdata/" ) )
            {
                return false;
            }
            return PathUtils::NormalizeVirtualPath( value, normalized );
        }

        bool VfsLuaFileSystem::Exists( const std::string& path, bool fileOnly,
                                       bool directoryOnly ) const
        {
            if( !m_Snapshot && !m_BaseFiles )
            {
                return false;
            }
            std::string modFileName;
            std::string normalized;
            if( !Normalize( path, modFileName, normalized ) )
            {
                return false;
            }

            if( !modFileName.empty() )
            {
                if( !m_Snapshot )
                {
                    return false;
                }
                if( normalized.empty() )
                {
                    return !fileOnly; // mod root is a directory
                }
                unsigned long long size = 0;
                const bool isFile =
                    m_Snapshot->FindModEntry( modFileName, normalized, size );
                bool isDirectory = false;
                std::vector< std::pair< std::string, bool > > children;
                if( m_Snapshot->GetModDirectoryEntries( modFileName, normalized,
                                                        children ) )
                {
                    isDirectory = !children.empty();
                }
                if( fileOnly )
                {
                    return isFile;
                }
                if( directoryOnly )
                {
                    return isDirectory;
                }
                return isFile || isDirectory;
            }

            bool isFile = false;
            bool isDirectory = false;
            if( m_Snapshot )
            {
                VfsFile file;
                isFile = m_Snapshot->Resolve( normalized, file );

                const std::string prefix = normalized.empty()
                    ? std::string()
                    : PathUtils::ToLowerAscii( normalized ) + "/";
                const std::vector< VfsFile >& files = m_Snapshot->GetFiles();
                for( std::size_t i = 0; i < files.size(); ++i )
                {
                    if( prefix.empty() ||
                        files[ i ].key.compare( 0, prefix.size(), prefix ) == 0 )
                    {
                        isDirectory = true;
                        break;
                    }
                }
            }

            bool baseFile = false;
            bool baseDirectory = false;
            if( m_BaseFiles && !normalized.empty() )
            {
                bool baseIsDirectory = false;
                if( m_BaseFiles->Exists( normalized, baseIsDirectory ) )
                {
                    baseFile = !baseIsDirectory;
                    baseDirectory = baseIsDirectory;
                }
            }

            if( fileOnly )
            {
                return isFile || baseFile;
            }
            if( directoryOnly )
            {
                return isDirectory || baseDirectory;
            }
            return isFile || isDirectory || baseFile || baseDirectory;
        }

        bool VfsLuaFileSystem::ReadFile( const std::string& path,
                                         std::string& contents ) const
        {
            contents.clear();
            if( !m_Snapshot && !m_BaseFiles )
            {
                return false;
            }
            std::string modFileName;
            std::string normalized;
            if( !Normalize( path, modFileName, normalized ) || normalized.empty() )
            {
                return false;
            }

            if( !modFileName.empty() )
            {
                if( !m_Snapshot )
                {
                    return false;
                }
                std::vector< unsigned char > data;
                std::string error;
                if( !m_Snapshot->ReadModEntry( modFileName, normalized, data,
                                               kMaxReadSize, error ) )
                {
                    return false;
                }
                contents.assign( data.begin(), data.end() );
                return true;
            }

            if( m_Snapshot )
            {
                VfsFileHandle handle;
                std::string error;
                if( VfsSnapshot::Open( m_Snapshot, normalized, handle, error ) )
                {
                    std::vector< unsigned char > data;
                    if( handle.Read( data, error ) )
                    {
                        contents.assign( data.begin(), data.end() );
                        return true;
                    }
                }
            }

            // Mods have priority (arbitrated by the VFS snapshot); only when
            // the path is not provided by a mod fall back to the original
            // game files.
            if( m_BaseFiles )
            {
                return m_BaseFiles->ReadFile( normalized, contents );
            }
            return false;
        }

        bool VfsLuaFileSystem::GetDirectoryEntries(
            const std::string& path,
            std::vector< std::pair< std::string, bool > >& entries ) const
        {
            entries.clear();
            if( !m_Snapshot && !m_BaseFiles )
            {
                return false;
            }
            std::string modFileName;
            std::string normalized;
            if( !Normalize( path, modFileName, normalized ) )
            {
                return false;
            }

            if( !modFileName.empty() )
            {
                return m_Snapshot &&
                       m_Snapshot->GetModDirectoryEntries( modFileName,
                                                           normalized,
                                                           entries );
            }

            const std::string prefix = normalized.empty()
                ? std::string()
                : PathUtils::ToLowerAscii( normalized ) + "/";
            std::set< std::string > seenFiles;
            std::set< std::string > seenDirectories;
            if( m_Snapshot )
            {
                const std::vector< VfsFile >& files = m_Snapshot->GetFiles();
                for( std::size_t i = 0; i < files.size(); ++i )
                {
                    if( !prefix.empty() &&
                        files[ i ].key.compare( 0, prefix.size(), prefix ) != 0 )
                    {
                        continue;
                    }
                    const std::string rest =
                        files[ i ].key.substr( prefix.size() );
                    const std::size_t slash = rest.find( '/' );
                    if( slash == std::string::npos )
                    {
                        if( seenFiles.insert( rest ).second )
                        {
                            entries.push_back( std::make_pair( rest, false ) );
                        }
                    }
                    else
                    {
                        const std::string directory = rest.substr( 0, slash );
                        if( seenDirectories.insert( directory ).second )
                        {
                            entries.push_back(
                                std::make_pair( directory, true ) );
                        }
                    }
                }
            }

            // Fallback to loose base-game directories when no mod entry
            // provides the path. RCF archives are hash-only and therefore
            // cannot be enumerated (their files remain readable by name).
            bool baseListed = false;
            if( m_BaseFiles && !normalized.empty() )
            {
                std::vector< std::pair< std::string, bool > > baseEntries;
                if( m_BaseFiles->GetDirectoryEntries( normalized,
                                                      baseEntries ) )
                {
                    baseListed = true;
                    for( std::size_t i = 0; i < baseEntries.size(); ++i )
                    {
                        const std::string key = PathUtils::ToLowerAscii(
                            baseEntries[ i ].first );
                        if( baseEntries[ i ].second )
                        {
                            if( seenFiles.count( key ) == 0 &&
                                seenDirectories.insert( key ).second )
                            {
                                entries.push_back( baseEntries[ i ] );
                            }
                        }
                        else
                        {
                            if( seenDirectories.count( key ) == 0 &&
                                seenFiles.insert( key ).second )
                            {
                                entries.push_back( baseEntries[ i ] );
                            }
                        }
                    }
                }
            }
            return m_Snapshot != NULL || baseListed;
        }
    }
}
