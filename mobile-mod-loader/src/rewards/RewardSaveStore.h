#ifndef MOBILE_MOD_LOADER_REWARD_SAVE_STORE_H
#define MOBILE_MOD_LOADER_REWARD_SAVE_STORE_H

#include "rewards/RewardSaveRecovery.h"
#include "rewards/RewardSaveSerializer.h"
#include "rewards/RewardSaveValidator.h"

#include <string>

namespace MobileModLoader
{
    enum class RewardSaveLoadStatus
    {
        Missing,
        Loaded,
        RecoveredFromBackup,
        RecoveredFromTemporary,
        Corrupt,
        UnsupportedVersion,
        UnsupportedCriticalRecord,
        SaveMismatch,
        SaveUnverifiable,
        InvalidSaveIdentity,
        InvalidData,
        IoError
    };

    struct RewardSaveLoadResult
    {
        RewardSaveLoadResult();

        RewardSaveLoadStatus status;
        RewardSaveData data;
        std::string message;
        std::string sourcePath;
        std::string quarantinedPath;

        bool IsLoaded() const;
        bool HasUsableData() const;
    };

    struct RewardSaveStoreOptions
    {
        RewardSaveStoreOptions();

        bool createBackup;
        bool verifyAfterCommit;
        bool enableDirectorySync;
        bool quarantineCorrupt;
        // A sidecar bound to another save is never replaced unless this is
        // explicitly enabled; the old file is quarantined first.
        bool allowReplaceMismatchedSidecar;
        RewardSaveFaultInjector* faultInjector;
    };

    struct RewardSaveWriteResult
    {
        RewardSaveWriteResult();

        bool success;
        bool committed;
        bool backupCreated;
        bool directorySynced;
        std::string error;
        std::string path;
        std::string quarantinedPath;
    };

    class RewardSaveStore
    {
    public:
        explicit RewardSaveStore(
            const std::string& sidecarPath,
            const RewardSaveStoreOptions& options = RewardSaveStoreOptions() );

        // "<savefile>.mmlext"; an input already ending in .mmlext is returned
        // unchanged.
        static std::string SidecarPathForSave( const std::string& savePath );

        const std::string& GetPath() const;

        // Read-only selection order: main -> backup -> temporary. A valid main
        // always wins, even if the backup is newer. Unsupported versions and
        // critical extensions are never downgraded or overwritten.
        RewardSaveLoadResult Load( const SaveIdentity& save );

        // Binds the records to `save`, validates, serializes, and commits
        // through RewardSaveRecovery. Existing valid data is backed up before
        // replacement; corrupt data is quarantined when configured.
        RewardSaveWriteResult Save( const RewardSaveData& data,
                                    const SaveIdentity& save );

    private:
        struct Inspection
        {
            Inspection();

            RewardSaveLoadStatus status;
            RewardSaveData data;
            std::string message;
        };

        Inspection Inspect( const std::string& path, const SaveIdentity& save );

        std::string m_Path;
        RewardSaveStoreOptions m_Options;
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_SAVE_STORE_H
