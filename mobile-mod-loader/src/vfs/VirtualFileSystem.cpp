#include "VirtualFileSystem.h"

#include "util/PathUtils.h"

#include <algorithm>

namespace MobileModLoader
{
    namespace
    {
        bool CompareCandidates( const VfsFile& a, const VfsFile& b )
        {
            if( a.priority != b.priority )
            {
                return a.priority > b.priority;
            }
            const std::string left = PathUtils::ToLowerAscii( a.modFileName );
            const std::string right = PathUtils::ToLowerAscii( b.modFileName );
            if( left != right )
            {
                return left < right;
            }
            if( a.sourceRank != b.sourceRank )
            {
                return a.sourceRank < b.sourceRank;
            }
            return a.offset < b.offset;
        }

        bool BelongsToMod( const VfsFile& file, const std::string& modFileName )
        {
            return PathUtils::ToLowerAscii( file.modFileName ) ==
                   PathUtils::ToLowerAscii( modFileName );
        }
    }

    VirtualFileSystem::VirtualFileSystem()
    {
    }

    void VirtualFileSystem::Clear()
    {
        m_Candidates.clear();
        m_Winners.clear();
        m_Conflicts.clear();
    }

    void VirtualFileSystem::Mount( const ModContent& content, int priority )
    {
        // Replace previous entries of the same mod (idempotent mount).
        for( std::map< std::string, std::vector< VfsFile > >::iterator it =
                 m_Candidates.begin(); it != m_Candidates.end(); )
        {
            std::vector< VfsFile >& files = it->second;
            files.erase(
                std::remove_if( files.begin(), files.end(),
                    [ &content ]( const VfsFile& file ) {
                        return BelongsToMod( file, content.modFileName );
                    } ),
                files.end() );
            if( files.empty() )
            {
                m_Candidates.erase( it++ );
            }
            else
            {
                ++it;
            }
        }

        for( std::size_t i = 0; i < content.files.size(); ++i )
        {
            const ModFileEntry& entry = content.files[ i ];
            VfsFile file;
            file.path = entry.virtualPath;
            file.key = entry.normalizedKey;
            file.archiveEntryPath = entry.archiveEntryPath;
            file.modFileName = content.modFileName;
            file.archivePath = content.archivePath;
            file.size = entry.size;
            file.offset = entry.offset;
            file.priority = priority;
            file.sourceRoot = entry.sourceRoot;
            file.sourceRank = entry.sourceRank;
            file.generated = false;
            m_Candidates[ file.key ].push_back( file );
        }

        RebuildDerived();
    }

    bool VirtualFileSystem::Unmount( const std::string& modFileName )
    {
        bool removed = false;
        for( std::map< std::string, std::vector< VfsFile > >::iterator it =
                 m_Candidates.begin(); it != m_Candidates.end(); )
        {
            std::vector< VfsFile >& files = it->second;
            const std::size_t before = files.size();
            files.erase(
                std::remove_if( files.begin(), files.end(),
                    [ &modFileName ]( const VfsFile& file ) {
                        return BelongsToMod( file, modFileName );
                    } ),
                files.end() );
            if( files.size() != before )
            {
                removed = true;
            }
            if( files.empty() )
            {
                m_Candidates.erase( it++ );
            }
            else
            {
                ++it;
            }
        }
        if( removed )
        {
            RebuildDerived();
        }
        return removed;
    }

    bool VirtualFileSystem::Resolve( const std::string& path, VfsFile& out ) const
    {
        const std::string key = MakeKey( path );
        const std::map< std::string, std::vector< VfsFile > >::const_iterator it =
            m_Candidates.find( key );
        if( it == m_Candidates.end() || it->second.empty() )
        {
            return false;
        }
        out = it->second.front(); // sorted highest priority first
        return true;
    }

    const std::vector< VfsFile >& VirtualFileSystem::GetFiles() const
    {
        return m_Winners;
    }

    const std::vector< VfsConflict >& VirtualFileSystem::GetConflicts() const
    {
        return m_Conflicts;
    }

    std::size_t VirtualFileSystem::GetFileCount() const
    {
        return m_Winners.size();
    }

    std::size_t VirtualFileSystem::GetConflictCount() const
    {
        return m_Conflicts.size();
    }

    std::string VirtualFileSystem::MakeKey( const std::string& path )
    {
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( path, normalized ) )
        {
            return std::string();
        }
        return PathUtils::ToLowerAscii( normalized );
    }

    void VirtualFileSystem::RebuildDerived()
    {
        m_Winners.clear();
        m_Conflicts.clear();

        for( std::map< std::string, std::vector< VfsFile > >::iterator it =
                 m_Candidates.begin(); it != m_Candidates.end(); ++it )
        {
            std::vector< VfsFile >& files = it->second;
            std::sort( files.begin(), files.end(), CompareCandidates );
            m_Winners.push_back( files.front() );
            if( files.size() > 1 )
            {
                VfsConflict conflict;
                conflict.path = files.front().path;
                conflict.candidates = files;
                m_Conflicts.push_back( conflict );
            }
        }
    }
}
