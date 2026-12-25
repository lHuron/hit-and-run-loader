#include "VfsSnapshot.h"

#include "util/PathUtils.h"

#include <cstring>
#include <set>

namespace MobileModLoader
{
    ArchiveReader::ArchiveReader( const std::string& archivePath )
        : m_Path( archivePath )
    {
    }

    bool ArchiveReader::Open( std::string& error )
    {
        return m_Archive.Open( m_Path, error );
    }

    bool ArchiveReader::ReadFile( const VfsFile& file,
                                  std::vector< unsigned char >& data,
                                  std::string& error )
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Archive.ReadFile( file.archiveEntryPath, data, file.size, error );
    }

    bool ArchiveReader::ReadRange( const VfsFile& file,
                                   unsigned long long offset,
                                   void* buffer,
                                   std::size_t size,
                                   std::string& error )
    {
        LspaArchive::Entry entry;
        entry.path = file.archiveEntryPath;
        entry.size = file.size;
        entry.offset = file.offset;

        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Archive.ReadRange( entry, offset, buffer, size, error );
    }

    const std::string& ArchiveReader::GetPath() const
    {
        return m_Path;
    }

    bool ArchiveReader::ReadEntry( const std::string& entryPath,
                                   std::vector< unsigned char >& data,
                                   std::size_t maxSize,
                                   std::string& error )
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Archive.ReadFile( entryPath, data, maxSize, error );
    }

    const std::vector< LspaArchive::Entry >& ArchiveReader::GetEntries() const
    {
        return m_Archive.GetEntries();
    }

    VfsFileHandle::VfsFileHandle()
        : m_HasGenerated( false )
    {
    }

    bool VfsFileHandle::IsValid() const
    {
        return m_HasGenerated || m_Archive.get() != NULL;
    }

    const VfsFile& VfsFileHandle::GetFile() const
    {
        return m_File;
    }

    bool VfsFileHandle::Read( std::vector< unsigned char >& data,
                              std::string& error ) const
    {
        if( !IsValid() )
        {
            error = "invalid VFS handle";
            return false;
        }
        if( m_HasGenerated )
        {
            error.clear();
            data.assign( m_GeneratedData.begin(), m_GeneratedData.end() );
            return true;
        }
        return m_Archive->ReadFile( m_File, data, error );
    }

    bool VfsFileHandle::ReadRange( unsigned long long offset,
                                   void* buffer,
                                   std::size_t size,
                                   std::string& error ) const
    {
        if( !IsValid() )
        {
            error = "invalid VFS handle";
            return false;
        }
        if( offset > m_File.size || size > m_File.size - offset )
        {
            error = "range outside VFS file: " + m_File.path;
            return false;
        }
        if( m_HasGenerated )
        {
            if( size > 0 && buffer == NULL )
            {
                error = "null range buffer";
                return false;
            }
            error.clear();
            if( size > 0 )
            {
                std::memcpy( buffer, m_GeneratedData.data() + offset,
                             static_cast< std::size_t >( size ) );
            }
            return true;
        }
        return m_Archive->ReadRange( m_File, offset, buffer, size, error );
    }

    VfsSnapshot::VfsSnapshot()
    {
    }

    bool VfsSnapshot::Build( const VirtualFileSystem& vfs,
                             const std::vector< ModContent >& contents,
                             std::string& error )
    {
        error.clear();
        m_Resolved.clear();
        m_Generated.clear();
        m_Suppressed.clear();
        m_RewardIdentities.clear();
        m_Archives.clear();
        m_Files.clear();
        m_Conflicts.clear();
        m_Contents.clear();

        m_Files = vfs.GetFiles();
        m_Conflicts = vfs.GetConflicts();
        m_Contents = contents;

        std::set< std::string > archivePaths;
        for( std::size_t i = 0; i < m_Files.size(); ++i )
        {
            m_Resolved[ m_Files[ i ].key ] = m_Files[ i ];
            archivePaths.insert( m_Files[ i ].archivePath );
        }
        // Every mounted mod needs its archive open: the per-mod namespace
        // serves entries that are not part of the merged VFS at all (for
        // example Resources/), and a mod may have lost every conflict.
        for( std::size_t i = 0; i < m_Contents.size(); ++i )
        {
            archivePaths.insert( m_Contents[ i ].archivePath );
        }

        for( std::set< std::string >::const_iterator it = archivePaths.begin();
             it != archivePaths.end(); ++it )
        {
            std::shared_ptr< ArchiveReader > reader( new ArchiveReader( *it ) );
            std::string openError;
            if( !reader->Open( openError ) )
            {
                error = openError;
                return false; // all-or-nothing
            }
            m_Archives[ *it ] = reader;
        }
        return true;
    }

    bool VfsSnapshot::Resolve( const std::string& path, VfsFile& out ) const
    {
        const std::string key = VirtualFileSystem::MakeKey( path );
        if( key.empty() || m_Suppressed.find( key ) != m_Suppressed.end() )
        {
            return false;
        }
        const std::map< std::string, GeneratedFile >::const_iterator generated =
            m_Generated.find( key );
        if( generated != m_Generated.end() )
        {
            out = VfsFile();
            out.path = generated->second.path;
            out.key = key;
            out.modFileName = generated->second.sourceMod;
            out.size = generated->second.content.size();
            out.offset = 0;
            out.priority = 0;
            out.sourceRoot = ModSourceRoot::CustomFiles;
            out.sourceRank = 0;
            out.generated = true;
            return true;
        }
        const std::map< std::string, VfsFile >::const_iterator it = m_Resolved.find( key );
        if( it == m_Resolved.end() )
        {
            return false;
        }
        out = it->second;
        out.generated = false;
        return true;
    }

    void VfsSnapshot::SetGeneratedFile( const std::string& path,
                                        const std::string& content,
                                        const std::string& sourceMod )
    {
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( path, normalized ) )
        {
            return;
        }
        const std::string key = VirtualFileSystem::MakeKey( normalized );
        if( key.empty() )
        {
            return;
        }
        GeneratedFile file;
        file.path = normalized;
        file.content = content;
        file.sourceMod = sourceMod;
        m_Generated[ key ] = file;
        m_Suppressed.erase( key );
    }

    void VfsSnapshot::SetRewardIdentities(
        const std::vector< RewardStableIdentity >& identities )
    {
        m_RewardIdentities = identities;
    }

    const std::vector< RewardStableIdentity >& VfsSnapshot::GetRewardIdentities() const
    {
        return m_RewardIdentities;
    }

    void VfsSnapshot::SuppressPath( const std::string& path )
    {
        const std::string key = VirtualFileSystem::MakeKey( path );
        if( key.empty() )
        {
            return;
        }
        m_Suppressed.insert( key );
        m_Generated.erase( key );
    }

    bool VfsSnapshot::Open( const std::shared_ptr< const VfsSnapshot >& snapshot,
                            const std::string& path,
                            VfsFileHandle& out,
                            std::string& error )
    {
        error.clear();
        out = VfsFileHandle();
        if( !snapshot )
        {
            error = "null VFS snapshot";
            return false;
        }

        VfsFile file;
        if( !snapshot->Resolve( path, file ) )
        {
            error = "path not found in VFS: " + path;
            return false;
        }
        if( file.generated )
        {
            const std::map< std::string, GeneratedFile >::const_iterator generated =
                snapshot->m_Generated.find( file.key );
            if( generated == snapshot->m_Generated.end() )
            {
                error = "generated file missing in VFS: " + path;
                return false;
            }
            out.m_Snapshot = snapshot;
            out.m_File = file;
            out.m_HasGenerated = true;
            out.m_GeneratedData = generated->second.content;
            return true;
        }
        const std::map< std::string, std::shared_ptr< ArchiveReader > >::const_iterator it =
            snapshot->m_Archives.find( file.archivePath );
        if( it == snapshot->m_Archives.end() )
        {
            error = "archive not open for VFS file: " + file.archiveEntryPath;
            return false;
        }

        out.m_Snapshot = snapshot;
        out.m_Archive = it->second;
        out.m_File = file;
        return true;
    }

    const std::vector< VfsFile >& VfsSnapshot::GetFiles() const
    {
        return m_Files;
    }

    const std::vector< VfsConflict >& VfsSnapshot::GetConflicts() const
    {
        return m_Conflicts;
    }

    const std::vector< ModContent >& VfsSnapshot::GetContents() const
    {
        return m_Contents;
    }

    std::size_t VfsSnapshot::GetFileCount() const
    {
        return m_Files.size();
    }

    std::size_t VfsSnapshot::GetConflictCount() const
    {
        return m_Conflicts.size();
    }

    std::shared_ptr< ArchiveReader > VfsSnapshot::FindArchive(
        const std::string& modFileName ) const
    {
        const std::string wanted = PathUtils::ToLowerAscii( modFileName );
        for( std::size_t i = 0; i < m_Contents.size(); ++i )
        {
            if( PathUtils::ToLowerAscii( m_Contents[ i ].modFileName ) != wanted )
            {
                continue;
            }
            const std::map< std::string, std::shared_ptr< ArchiveReader > >::const_iterator it =
                m_Archives.find( m_Contents[ i ].archivePath );
            if( it != m_Archives.end() )
            {
                return it->second;
            }
        }
        return std::shared_ptr< ArchiveReader >();
    }

    bool VfsSnapshot::ResolveModEntry( const std::string& modFileName,
                                       const std::string& entryPath,
                                       VfsFile& out ) const
    {
        out = VfsFile();
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( entryPath, normalized ) )
        {
            return false;
        }
        const std::shared_ptr< ArchiveReader > reader = FindArchive( modFileName );
        if( !reader )
        {
            return false;
        }
        const std::string wanted = PathUtils::ToLowerAscii( normalized );
        const std::vector< LspaArchive::Entry >& entries = reader->GetEntries();
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            std::string path;
            if( !PathUtils::NormalizeVirtualPath( entries[ i ].path, path ) )
            {
                continue;
            }
            if( PathUtils::ToLowerAscii( path ) != wanted )
            {
                continue;
            }
            out.path = "/Mods/" + modFileName + "/" + normalized;
            out.key = wanted;
            out.archiveEntryPath = entries[ i ].path;
            out.modFileName = modFileName;
            out.archivePath = reader->GetPath();
            out.size = entries[ i ].size;
            out.offset = entries[ i ].offset;
            out.priority = 0;
            out.sourceRoot = ModSourceRoot::CustomFiles;
            out.sourceRank = 0;
            out.generated = false;
            return true;
        }
        return false;
    }

    bool VfsSnapshot::FindModEntry( const std::string& modFileName,
                                    const std::string& entryPath,
                                    unsigned long long& size ) const
    {
        size = 0;
        VfsFile file;
        if( !ResolveModEntry( modFileName, entryPath, file ) )
        {
            return false;
        }
        size = file.size;
        return true;
    }

    bool VfsSnapshot::OpenModEntry(
        const std::shared_ptr< const VfsSnapshot >& snapshot,
        const std::string& modFileName,
        const std::string& entryPath,
        VfsFileHandle& out,
        std::string& error )
    {
        error.clear();
        out = VfsFileHandle();
        if( !snapshot )
        {
            error = "null VFS snapshot";
            return false;
        }

        VfsFile file;
        if( !snapshot->ResolveModEntry( modFileName, entryPath, file ) )
        {
            error = "path not found in mod archive: " + modFileName + "/" + entryPath;
            return false;
        }
        const std::map< std::string, std::shared_ptr< ArchiveReader > >::const_iterator it =
            snapshot->m_Archives.find( file.archivePath );
        if( it == snapshot->m_Archives.end() )
        {
            error = "archive not open for VFS file: " + file.archiveEntryPath;
            return false;
        }

        out.m_Snapshot = snapshot;
        out.m_Archive = it->second;
        out.m_File = file;
        return true;
    }

    bool VfsSnapshot::ReadModEntry( const std::string& modFileName,
                                    const std::string& entryPath,
                                    std::vector< unsigned char >& data,
                                    std::size_t maxSize,
                                    std::string& error ) const
    {
        data.clear();
        error.clear();
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( entryPath, normalized ) )
        {
            error = "invalid mod path: " + entryPath;
            return false;
        }
        const std::shared_ptr< ArchiveReader > reader = FindArchive( modFileName );
        if( !reader )
        {
            error = "mod archive not available: " + modFileName;
            return false;
        }
        return reader->ReadEntry( normalized, data, maxSize, error );
    }

    bool VfsSnapshot::GetModDirectoryEntries(
        const std::string& modFileName,
        const std::string& directory,
        std::vector< std::pair< std::string, bool > >& entries ) const
    {
        entries.clear();
        const std::shared_ptr< ArchiveReader > reader = FindArchive( modFileName );
        if( !reader )
        {
            return false;
        }

        std::string normalized;
        if( !directory.empty() &&
            !PathUtils::NormalizeVirtualPath( directory, normalized ) )
        {
            return false;
        }
        if( !normalized.empty() )
        {
            normalized += '/';
        }
        const std::string prefix = PathUtils::ToLowerAscii( normalized );

        std::set< std::string > files;
        std::set< std::string > directories;
        const std::vector< LspaArchive::Entry >& all = reader->GetEntries();
        for( std::size_t i = 0; i < all.size(); ++i )
        {
            std::string path;
            if( !PathUtils::NormalizeVirtualPath( all[ i ].path, path ) )
            {
                continue;
            }
            if( !prefix.empty() &&
                PathUtils::ToLowerAscii( path ).compare( 0, prefix.size(), prefix ) != 0 )
            {
                continue;
            }
            const std::string rest = path.substr( prefix.size() );
            if( rest.empty() )
            {
                continue;
            }
            const std::size_t slash = rest.find( '/' );
            if( slash == std::string::npos )
            {
                files.insert( rest );
            }
            else
            {
                directories.insert( rest.substr( 0, slash ) );
            }
        }

        for( std::set< std::string >::const_iterator it = files.begin();
             it != files.end(); ++it )
        {
            entries.push_back( std::make_pair( *it, false ) );
        }
        for( std::set< std::string >::const_iterator it = directories.begin();
             it != directories.end(); ++it )
        {
            entries.push_back( std::make_pair( *it, true ) );
        }
        return true;
    }
}
