#ifndef MOBILE_MOD_LOADER_VIRTUAL_FILE_SYSTEM_H
#define MOBILE_MOD_LOADER_VIRTUAL_FILE_SYSTEM_H

#include "mods/ModContent.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // A file registered in the VFS. It points back to the .lmlm entry so a
    // future RAD adapter can read it without copying or touching game files.
    struct VfsFile
    {
        std::string path;        // display path ('/'-separated)
        std::string key;         // lowercase lookup key
        std::string archiveEntryPath; // full path inside the .lmlm
        std::string modFileName;
        std::string archivePath;
        unsigned long long size;
        unsigned long long offset;
        int priority;
        ModSourceRoot sourceRoot;
        int sourceRank; // lower wins inside the same mod
        bool generated; // synthetic content (e.g. composed rewards.mfk)
    };

    struct VfsConflict
    {
        std::string path;
        std::vector< VfsFile > candidates; // highest priority first
    };

    // Engine-independent overlay filesystem. It only stores metadata: it
    // never writes, extracts or modifies game files.
    class VirtualFileSystem
    {
    public:
        VirtualFileSystem();

        void Clear();

        // Mounts one mod's CustomFiles. Higher `priority` wins. Mounting the
        // same mod again replaces its previous entries.
        void Mount( const ModContent& content, int priority );

        // Removes every entry from `modFileName`. Returns true if any existed.
        bool Unmount( const std::string& modFileName );

        bool Resolve( const std::string& path, VfsFile& out ) const;

        // All resolved (winning) files, sorted by key.
        const std::vector< VfsFile >& GetFiles() const;
        const std::vector< VfsConflict >& GetConflicts() const;

        std::size_t GetFileCount() const;
        std::size_t GetConflictCount() const;

        static std::string MakeKey( const std::string& path );

    private:
        void RebuildDerived();

        std::map< std::string, std::vector< VfsFile > > m_Candidates;
        std::vector< VfsFile > m_Winners;
        std::vector< VfsConflict > m_Conflicts;
    };
}

#endif // MOBILE_MOD_LOADER_VIRTUAL_FILE_SYSTEM_H
