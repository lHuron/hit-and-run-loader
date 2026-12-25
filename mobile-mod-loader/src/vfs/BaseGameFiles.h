#ifndef MOBILE_MOD_LOADER_BASE_GAME_FILES_H
#define MOBILE_MOD_LOADER_BASE_GAME_FILES_H

//=============================================================================
// Read-only access to the original game files.
//
// Lua path handlers run on the RAD drive thread while it is servicing a file
// open request. Issuing another synchronous RAD request from there would wait
// on the same thread and deadlock, so this provider reads the game root
// directly instead: loose files first (as RAD's drive does for the normal
// loading order) and then files inside the root's cement libraries (.rcf).
//
// Paths are normalized game-relative paths ('/' separators, no leading
// separator, no traversal). Reads are bounded in size and time and successful
// small files are kept in a bounded LRU cache. The provider is independent of
// the engine/RAD and can be exercised with synthetic roots in host tests.
//=============================================================================

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    class BaseGameFileSystem
    {
    public:
        virtual ~BaseGameFileSystem() {}

        // `path` is a normalized game-relative path. `isDirectory` reports
        // whether the path is a loose directory (RCF entries are files).
        virtual bool Exists( const std::string& path, bool& isDirectory ) = 0;

        // On failure `contents` is cleared.
        virtual bool ReadFile( const std::string& path,
                               std::string& contents ) = 0;

        // Lists the direct children of a loose base-game directory. RCF
        // archives store only hashes, so their entries cannot be enumerated;
        // implementations that cannot list a path return false and clear
        // `entries`. Names are returned as stored on disk.
        virtual bool GetDirectoryEntries(
            const std::string& path,
            std::vector< std::pair< std::string, bool > >& entries )
        {
            (void)path;
            entries.clear();
            return false;
        }
    };

    struct BaseGameFileLimits
    {
        BaseGameFileLimits()
            : maxFileSize( 64u * 1024u * 1024u ),
              timeoutMs( 5000 ),
              maxCacheEntryBytes( 4u * 1024u * 1024u ),
              maxCacheBytes( 16u * 1024u * 1024u ),
              maxCacheEntries( 64 )
        {
        }

        std::size_t maxFileSize;
        // 0 makes every attempt time out immediately (useful in tests).
        unsigned int timeoutMs;
        std::size_t maxCacheEntryBytes;
        std::size_t maxCacheBytes;
        std::size_t maxCacheEntries;
    };

    class DirectoryBaseGameFileSystem : public BaseGameFileSystem
    {
    public:
        explicit DirectoryBaseGameFileSystem(
            const std::string& gameRoot,
            const BaseGameFileLimits& limits = BaseGameFileLimits() );
        ~DirectoryBaseGameFileSystem();

        bool Exists( const std::string& path, bool& isDirectory );
        bool ReadFile( const std::string& path, std::string& contents );
        bool GetDirectoryEntries(
            const std::string& path,
            std::vector< std::pair< std::string, bool > >& entries );

        const std::string& GetRoot() const;

    private:
        DirectoryBaseGameFileSystem( const DirectoryBaseGameFileSystem& );
        DirectoryBaseGameFileSystem& operator=(
            const DirectoryBaseGameFileSystem& );

        struct Impl;
        Impl* m_Impl;
    };

    // Builds a provider rooted at SHAR_GAME_ROOT, falling back to the current
    // working directory (desktop/host). Returns null when neither is usable.
    std::shared_ptr< BaseGameFileSystem > CreateDefaultBaseGameFileSystem();

    // Same provider, reusing the last instance while the default game root
    // stays the same. Existence checks through this cache avoid rescanning
    // the root's cement libraries for every queried file; loose-file changes
    // are still visible because Exists() checks the filesystem each call.
    std::shared_ptr< BaseGameFileSystem > GetCachedDefaultBaseGameFileSystem();
}

#endif // MOBILE_MOD_LOADER_BASE_GAME_FILES_H
