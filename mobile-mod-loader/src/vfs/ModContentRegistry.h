#ifndef MOBILE_MOD_LOADER_MOD_CONTENT_REGISTRY_H
#define MOBILE_MOD_LOADER_MOD_CONTENT_REGISTRY_H

#include "MobileModLoader.h"
#include "../mods/ModContent.h"
#include "BaseGameFiles.h"
#include "VfsSnapshot.h"

#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace MobileModLoader
{
    namespace Lua
    {
        class ModRedirectMap;
    }

    struct ArchiveStamp
    {
        std::string path;
        unsigned long long size;
        long long mtime;
        long long ctime;
        unsigned long long inode;
        std::string sha256;

        bool operator==( const ArchiveStamp& other ) const;
    };

    // Exact identity of the inputs used to build a snapshot. FNV-1a is only a
    // fast fingerprint; equality of this structure is the actual guarantee.
    struct BuildInputs
    {
        std::vector< std::string > orderedEnabledMods;
        std::vector< ArchiveStamp > archives;
        unsigned long long settingsRevision;
        unsigned long long scanGeneration;

        bool operator==( const BuildInputs& other ) const;
        unsigned long long Fingerprint() const;
    };

    enum class RefreshResult
    {
        Published,
        Unchanged,
        BuildFailed,
        Stale
    };

    // Coherent published snapshot and its content revision, read under the
    // same lock. Read-only: callers must never mutate the snapshot.
    struct PublishedSnapshotState
    {
        PublishedSnapshotState()
            : contentRevision( 0 )
        {
        }

        std::shared_ptr< const VfsSnapshot > snapshot;
        unsigned long long contentRevision;
    };

    // Builds the VFS from the mods currently enabled in ModManager and
    // publishes immutable snapshots. Disabled and invalid mods are never
    // mounted. No engine/RAD dependency.
    class ModContentRegistry
    {
    public:
        static ModContentRegistry& GetInstance();

        std::shared_ptr< const VfsSnapshot > GetSnapshot() const;

        // Read-only state queries used by the joint compatibility controller.
        // The snapshot and revision come from one lock acquisition. An
        // in-flight refresh includes pending and currently building requests.
        PublishedSnapshotState GetPublishedSnapshotState() const;
        bool IsRefreshInProgress() const;

        // Redirect/handler map published with the same content snapshot.
        // Returned empty before the first successful build.
        std::shared_ptr< const Lua::ModRedirectMap > GetRedirectMap() const;

        // Serialized by an internal build mutex. Never publishes a partial
        // snapshot; on failure the previous snapshot stays active.
        RefreshResult RefreshIfNeeded( ModManager& mods );

        // Asynchronous variant used by the UI. Captures an immutable copy of
        // the ModManager state on the calling thread, then builds in a worker.
        // Returns a generation token (never 0) for PollRefresh().
        unsigned long long BeginRefresh( ModManager& mods );

        // Non-blocking. Returns true once `generation` finished or was
        // superseded; in the latter case `result` is Stale. Older results are
        // never published over newer ones.
        bool PollRefresh( unsigned long long generation, RefreshResult& result );

        // Blocks until the worker is idle. Only for shutdown and tests; the UI
        // must never call it.
        void WaitForIdle();

        std::string GetLastBuildError() const;
        BuildInputs GetPublishedInputs() const;

        // Monotonic counter, incremented every time a new snapshot is
        // published. Caches that depend on mod content compare it.
        unsigned long long GetContentRevision() const;

        // Reward-script readability results from the last published build,
        // keyed by lowercase mod file name. The UI copies them into ModInfo.
        std::map< std::string, RewardScriptInfo > GetRewardScriptInfo() const;

        // Reads stat information and hashes .lmlm contents. The digest cache
        // key includes inode/ctime/mtime/size, so a content change that keeps
        // size and mtime still invalidates it. When `forceRehash` is true the
        // hashes are recomputed even if a cache entry exists (explicit
        // "Actualizar" scan).
        static BuildInputs CollectInputs(
            ModManager& mods,
            std::map< std::string, std::string >& digestCache,
            bool forceRehash = false );

        // Clears the in-memory digest cache; the next build reloads it from
        // the persistent cache file next to ModLoader.ini (tests/diagnostics).
        void ClearDigestCache();

    private:
        ModContentRegistry();
        ~ModContentRegistry();

        // Immutable capture of everything the worker needs. ModManager is
        // never shared with the worker.
        struct ActivationState
        {
            ActivationState()
                : settingsRevision( 0 ), scanGeneration( 0 ), generation( 0 ),
                  scanForcesRehash( false )
            {
            }
            std::vector< ModInfo > mods; // enabled and valid, in load order
            unsigned long long settingsRevision;
            unsigned long long scanGeneration;
            unsigned long long generation;
            bool scanForcesRehash;
            std::string digestCachePath;
        };

        static ActivationState CaptureState( ModManager& mods );

        // Shared core. With checkGeneration, returns Stale instead of
        // publishing when a newer generation was requested. `liveMods` is only
        // used by the synchronous path to detect changes during the build; the
        // worker always passes NULL.
        RefreshResult BuildState( const ActivationState& state,
                                  bool checkGeneration,
                                  const ModManager* liveMods );

        void LoadDigestCacheIfNeeded( const std::string& path );
        void SaveDigestCacheIfDirty();
        void WorkerLoop();

        mutable std::mutex m_Mutex;
        std::mutex m_BuildMutex;
        std::shared_ptr< const VfsSnapshot > m_Snapshot;
        std::shared_ptr< const Lua::ModRedirectMap > m_RedirectMap;
        BuildInputs m_PublishedInputs;
        bool m_HasPublished;
        std::atomic< unsigned long long > m_ContentRevision;
        std::string m_LastBuildError;
        // Digest cache and its persistent file state, guarded by m_BuildMutex.
        std::map< std::string, std::string > m_DigestCache;
        std::string m_DigestCacheLoadedPath;
        bool m_DigestCacheLoaded;
        bool m_DigestCacheDirty;
        // Scan generation whose forced explicit rehash was already applied.
        unsigned long long m_ForcedRehashScanGeneration;
        // Reward-script readability per mod, guarded by m_Mutex.
        std::map< std::string, RewardScriptInfo > m_RewardScriptInfo;

        // Shared base-game provider for reward script bases, guarded by
        // m_BuildMutex. Reusing it keeps the RCF index and small-file LRU cache
        // warm across rebuilds instead of rescanning RCFs on every toggle.
        std::shared_ptr< BaseGameFileSystem > m_BaseRewardFiles;
        std::string m_BaseRewardRootKey;

        // Worker state.
        std::atomic< unsigned long long > m_RequestedGeneration;
        std::thread m_Worker;
        mutable std::mutex m_WorkerMutex;
        std::condition_variable m_WorkerCv;
        std::condition_variable m_IdleCv;
        bool m_WorkerStop;
        bool m_HasPending;
        ActivationState m_Pending;
        unsigned long long m_CompletedGeneration;
        RefreshResult m_CompletedResult;
    };
}

#endif // MOBILE_MOD_LOADER_MOD_CONTENT_REGISTRY_H
