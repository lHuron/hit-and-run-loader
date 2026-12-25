#ifndef MOBILE_MOD_LOADER_VFS_SNAPSHOT_H
#define MOBILE_MOD_LOADER_VFS_SNAPSHOT_H

#include "VirtualFileSystem.h"
#include "archive/LspaArchive.h"

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    // Stable identity of one mod-provided "forsale" reward in the published
    // reward script. Used by the reward sidecar to persist purchases without
    // touching the original CharacterSheet layout.
    struct RewardStableIdentity
    {
        RewardStableIdentity() : level( 0 ) {}
        int level; // 1..7 as written in BindReward
        std::string name;
        std::string type; // skin, car, fe_toy
        std::string stableId;
        std::string canonicalKey;
    };

    // Owns one open .lmlm and serializes reads on it. Shared between the
    // snapshot and every handle created from it.
    class ArchiveReader
    {
    public:
        explicit ArchiveReader( const std::string& archivePath );

        bool Open( std::string& error );
        bool ReadFile( const VfsFile& file, std::vector< unsigned char >& data,
                       std::string& error );
        // Partial read of one VFS file, serialized with every other read on
        // the same archive. The range must lie inside the file.
        bool ReadRange( const VfsFile& file, unsigned long long offset,
                        void* buffer, std::size_t size, std::string& error );

        const std::string& GetPath() const;

        // Reads any entry of this archive by its archive-relative path
        // (bounded by maxSize). Used by the per-mod namespace.
        bool ReadEntry( const std::string& entryPath,
                        std::vector< unsigned char >& data,
                        std::size_t maxSize,
                        std::string& error );

        // Archive directory, immutable after Open().
        const std::vector< LspaArchive::Entry >& GetEntries() const;

    private:
        ArchiveReader( const ArchiveReader& ) = delete;
        ArchiveReader& operator=( const ArchiveReader& ) = delete;

        std::string m_Path;
        LspaArchive m_Archive;
        std::mutex m_Mutex;
    };

    class VfsSnapshot;

    // Keeps both the snapshot and the open archive alive for the duration of a
    // read. A later snapshot publication cannot invalidate it.
    class VfsFileHandle
    {
    public:
        VfsFileHandle();

        bool IsValid() const;
        const VfsFile& GetFile() const;
        bool Read( std::vector< unsigned char >& data, std::string& error ) const;
        // Partial read into a caller-provided buffer. The range must lie
        // inside the file; no allocation is performed.
        bool ReadRange( unsigned long long offset, void* buffer,
                        std::size_t size, std::string& error ) const;

    private:
        friend class VfsSnapshot;

        std::shared_ptr< const VfsSnapshot > m_Snapshot;
        std::shared_ptr< ArchiveReader > m_Archive;
        VfsFile m_File;
        bool m_HasGenerated;
        std::string m_GeneratedData;
    };

    // Immutable view of the VFS at one point in time. Once published it is
    // never modified; rebuilding produces a new object.
    class VfsSnapshot
    {
    public:
        VfsSnapshot();

        // All-or-nothing: if any .lmlm cannot be opened, returns false and the
        // snapshot must not be published.
        bool Build( const VirtualFileSystem& vfs,
                    const std::vector< ModContent >& contents,
                    std::string& error );

        bool Resolve( const std::string& path, VfsFile& out ) const;

        // Synthetic file content published with this snapshot. It wins over
        // any file mounted for the same path without modifying a mod archive.
        void SetGeneratedFile( const std::string& path,
                               const std::string& content,
                               const std::string& sourceMod );
        // Removes a mounted path from resolution while keeping it in the
        // diagnostics/file counts. Used to keep a partial reward script from
        // replacing the original game script.
        void SuppressPath( const std::string& path );

        void SetRewardIdentities( const std::vector< RewardStableIdentity >& identities );
        const std::vector< RewardStableIdentity >& GetRewardIdentities() const;

        // Per-mod namespace: entries of one .lmlm, addressed by mod file name
        // (e.g. "foo.lmlm") and archive-relative path (e.g. "Resources/x.lua").
        // Only the archives owned by this snapshot are reachable.
        bool FindModEntry( const std::string& modFileName,
                           const std::string& entryPath,
                           unsigned long long& size ) const;
        // Full descriptor for one entry of a mod's archive, including the
        // offset needed by range reads. Rejects unsafe paths.
        bool ResolveModEntry( const std::string& modFileName,
                              const std::string& entryPath,
                              VfsFile& out ) const;
        bool ReadModEntry( const std::string& modFileName,
                           const std::string& entryPath,
                           std::vector< unsigned char >& data,
                           std::size_t maxSize,
                           std::string& error ) const;
        bool GetModDirectoryEntries(
            const std::string& modFileName,
            const std::string& directory,
            std::vector< std::pair< std::string, bool > >& entries ) const;

        static bool Open( const std::shared_ptr< const VfsSnapshot >& snapshot,
                          const std::string& path,
                          VfsFileHandle& out,
                          std::string& error );
        // Opens an entry of one mod's archive without going through the merged
        // VFS. Used for /Mods/<file>/<entry> redirect targets.
        static bool OpenModEntry(
            const std::shared_ptr< const VfsSnapshot >& snapshot,
            const std::string& modFileName,
            const std::string& entryPath,
            VfsFileHandle& out,
            std::string& error );

        const std::vector< VfsFile >& GetFiles() const;
        const std::vector< VfsConflict >& GetConflicts() const;
        const std::vector< ModContent >& GetContents() const;
        std::size_t GetFileCount() const;
        std::size_t GetConflictCount() const;

    private:
        std::shared_ptr< ArchiveReader > FindArchive(
            const std::string& modFileName ) const;

        struct GeneratedFile
        {
            std::string path;
            std::string content;
            std::string sourceMod;
        };

        std::map< std::string, VfsFile > m_Resolved;
        std::map< std::string, GeneratedFile > m_Generated;
        std::set< std::string > m_Suppressed;
        std::vector< RewardStableIdentity > m_RewardIdentities;
        std::map< std::string, std::shared_ptr< ArchiveReader > > m_Archives;
        std::vector< VfsFile > m_Files;
        std::vector< VfsConflict > m_Conflicts;
        std::vector< ModContent > m_Contents;
    };
}

#endif // MOBILE_MOD_LOADER_VFS_SNAPSHOT_H
