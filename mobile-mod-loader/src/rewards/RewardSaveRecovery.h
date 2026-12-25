#ifndef MOBILE_MOD_LOADER_REWARD_SAVE_RECOVERY_H
#define MOBILE_MOD_LOADER_REWARD_SAVE_RECOVERY_H

#include <cstddef>
#include <string>

namespace MobileModLoader
{
    enum class RewardSaveWriteStage
    {
        BeforeTemporaryWrite,
        AfterTemporaryWrite,
        AfterTemporarySync,
        BeforeBackupWrite,
        AfterBackupWrite,
        BeforeRename,
        AfterRename,
        BeforeDirectorySync,
        AfterDirectorySync
    };

    // Test seam used to simulate an interruption at a precise transaction
    // stage. A production build passes NULL; returning true means "stop now as
    // if the process had died", leaving the files exactly at that stage.
    class RewardSaveFaultInjector
    {
    public:
        virtual ~RewardSaveFaultInjector();
        virtual bool ShouldFail( RewardSaveWriteStage stage ) = 0;
    };

    struct RewardSaveRecoveryOptions
    {
        RewardSaveRecoveryOptions();

        bool createBackup;
        bool enableDirectorySync;
        RewardSaveFaultInjector* faultInjector;
    };

    struct RewardSaveCommitResult
    {
        RewardSaveCommitResult();

        bool success;
        bool committed;
        bool backupCreated;
        bool directorySynced;
        std::string error;
    };

    class RewardSaveRecovery
    {
    public:
        static std::string TemporaryPath( const std::string& sidecarPath );
        static std::string BackupPath( const std::string& sidecarPath );
        static std::string MakeCorruptPath( const std::string& sidecarPath );

        static bool Exists( const std::string& path );
        static bool ReadFile( const std::string& path,
                              std::string& bytes,
                              std::size_t maxSize,
                              std::string& error );
        static bool RemoveFile( const std::string& path );

        // Renames `path` to a unique .corrupt-<time>-<pid>[-n] name. The file
        // is preserved; nothing is deleted.
        static bool Quarantine( const std::string& path,
                                std::string& quarantinedPath,
                                std::string& error );

        // Writes <path>.tmp with O_EXCL, fsyncs it, verifies the bytes, copies
        // the previous file to <path>.bak, and then renames the temporary file
        // over <path>. Directory fsync is attempted and reported separately,
        // because Android external storage may not support it.
        static RewardSaveCommitResult Commit(
            const std::string& sidecarPath,
            const std::string& bytes,
            const RewardSaveRecoveryOptions& options,
            std::size_t maxSize );
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_SAVE_RECOVERY_H
