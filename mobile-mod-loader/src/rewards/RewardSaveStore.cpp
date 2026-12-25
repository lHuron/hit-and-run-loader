#include "rewards/RewardSaveStore.h"

#include "util/PathUtils.h"

namespace MobileModLoader
{
    RewardSaveLoadResult::RewardSaveLoadResult()
        : status( RewardSaveLoadStatus::Missing )
    {
    }

    bool RewardSaveLoadResult::IsLoaded() const
    {
        return status == RewardSaveLoadStatus::Loaded ||
               status == RewardSaveLoadStatus::RecoveredFromBackup ||
               status == RewardSaveLoadStatus::RecoveredFromTemporary;
    }

    bool RewardSaveLoadResult::HasUsableData() const
    {
        return IsLoaded();
    }

    RewardSaveStoreOptions::RewardSaveStoreOptions()
        : createBackup( true ),
          verifyAfterCommit( true ),
          enableDirectorySync( true ),
          quarantineCorrupt( true ),
          allowReplaceMismatchedSidecar( false ),
          faultInjector( NULL )
    {
    }

    RewardSaveWriteResult::RewardSaveWriteResult()
        : success( false ),
          committed( false ),
          backupCreated( false ),
          directorySynced( false )
    {
    }

    RewardSaveStore::Inspection::Inspection()
        : status( RewardSaveLoadStatus::IoError )
    {
    }

    RewardSaveStore::RewardSaveStore( const std::string& sidecarPath,
                                      const RewardSaveStoreOptions& options )
        : m_Path( sidecarPath ),
          m_Options( options )
    {
    }

    std::string RewardSaveStore::SidecarPathForSave( const std::string& savePath )
    {
        if( savePath.empty() )
        {
            return std::string();
        }
        if( PathUtils::EndsWithCaseInsensitive( savePath, ".mmlext" ) )
        {
            return savePath;
        }
        return savePath + ".mmlext";
    }

    const std::string& RewardSaveStore::GetPath() const
    {
        return m_Path;
    }

    RewardSaveStore::Inspection RewardSaveStore::Inspect(
        const std::string& path,
        const SaveIdentity& save )
    {
        Inspection result;
        std::string bytes;
        std::string error;
        if( !RewardSaveRecovery::ReadFile( path, bytes,
                                           RewardSaveSerializer::kMaxFileSize,
                                           error ) )
        {
            result.status = RewardSaveLoadStatus::IoError;
            result.message = error;
            return result;
        }

        const RewardSaveDecodeResult decoded =
            RewardSaveSerializer::Deserialize( bytes );
        switch( decoded.status )
        {
        case RewardSaveDecodeStatus::Ok:
            break;
        case RewardSaveDecodeStatus::UnsupportedVersion:
        case RewardSaveDecodeStatus::UnsupportedFlags:
            result.status = RewardSaveLoadStatus::UnsupportedVersion;
            result.message = decoded.error;
            return result;
        case RewardSaveDecodeStatus::UnsupportedCriticalRecord:
            result.status = RewardSaveLoadStatus::UnsupportedCriticalRecord;
            result.message = decoded.error;
            return result;
        default:
            result.status = RewardSaveLoadStatus::Corrupt;
            result.message = decoded.error;
            return result;
        }

        if( !RewardSaveValidator::ValidateData( decoded.data, error ) )
        {
            result.status = RewardSaveLoadStatus::InvalidData;
            result.message = error;
            return result;
        }

        switch( RewardSaveValidator::CompareBinding( decoded.data, save, error ) )
        {
        case RewardSaveBindingResult::Match:
            result.status = RewardSaveLoadStatus::Loaded;
            result.data = decoded.data;
            return result;
        case RewardSaveBindingResult::Mismatch:
            result.status = RewardSaveLoadStatus::SaveMismatch;
            result.message = error;
            return result;
        case RewardSaveBindingResult::Unverifiable:
            result.status = RewardSaveLoadStatus::SaveUnverifiable;
            result.message = error;
            return result;
        case RewardSaveBindingResult::InvalidIdentity:
            result.status = RewardSaveLoadStatus::InvalidSaveIdentity;
            result.message = error;
            return result;
        }
        result.status = RewardSaveLoadStatus::InvalidData;
        result.message = "unclassified validation result";
        return result;
    }

    RewardSaveLoadResult RewardSaveStore::Load( const SaveIdentity& save )
    {
        RewardSaveLoadResult result;

        if( m_Path.empty() )
        {
            result.status = RewardSaveLoadStatus::IoError;
            result.message = "empty sidecar path";
            return result;
        }

        const std::string backup = RewardSaveRecovery::BackupPath( m_Path );
        const std::string temporary = RewardSaveRecovery::TemporaryPath( m_Path );

        if( !RewardSaveRecovery::Exists( m_Path ) )
        {
            RewardSaveLoadStatus fallbackStatus = RewardSaveLoadStatus::Missing;
            std::string fallbackMessage;
            std::string fallbackPath;

            if( RewardSaveRecovery::Exists( backup ) )
            {
                const Inspection restored = Inspect( backup, save );
                if( restored.status == RewardSaveLoadStatus::Loaded )
                {
                    result.status = RewardSaveLoadStatus::RecoveredFromBackup;
                    result.data = restored.data;
                    result.message = "main sidecar missing; loaded backup";
                    result.sourcePath = backup;
                    return result;
                }
                fallbackStatus = restored.status;
                fallbackMessage = "backup sidecar: " + restored.message;
                fallbackPath = backup;
            }
            if( RewardSaveRecovery::Exists( temporary ) )
            {
                const Inspection recovered = Inspect( temporary, save );
                if( recovered.status == RewardSaveLoadStatus::Loaded )
                {
                    result.status = RewardSaveLoadStatus::RecoveredFromTemporary;
                    result.data = recovered.data;
                    result.message = "main and backup missing; loaded temporary";
                    result.sourcePath = temporary;
                    return result;
                }
                if( fallbackStatus == RewardSaveLoadStatus::Missing )
                {
                    fallbackStatus = recovered.status;
                    fallbackMessage = "temporary sidecar: " + recovered.message;
                    fallbackPath = temporary;
                }
            }
            if( fallbackStatus != RewardSaveLoadStatus::Missing )
            {
                result.status = fallbackStatus;
                result.message = fallbackMessage + "; no usable sidecar";
                result.sourcePath = fallbackPath;
                return result;
            }
            result.status = RewardSaveLoadStatus::Missing;
            result.message = "sidecar not found";
            return result;
        }

        const Inspection main = Inspect( m_Path, save );
        if( main.status == RewardSaveLoadStatus::Loaded )
        {
            // A temporary file left by an interrupted transaction is never
            // allowed to replace a valid main sidecar.
            RewardSaveRecovery::RemoveFile( temporary );
            result.status = RewardSaveLoadStatus::Loaded;
            result.data = main.data;
            result.sourcePath = m_Path;
            return result;
        }

        if( main.status == RewardSaveLoadStatus::UnsupportedVersion ||
            main.status == RewardSaveLoadStatus::UnsupportedCriticalRecord ||
            main.status == RewardSaveLoadStatus::SaveMismatch ||
            main.status == RewardSaveLoadStatus::SaveUnverifiable ||
            main.status == RewardSaveLoadStatus::InvalidSaveIdentity ||
            main.status == RewardSaveLoadStatus::IoError )
        {
            result.status = main.status;
            result.message = main.message;
            result.sourcePath = m_Path;
            return result;
        }

        // Corrupt or semantically invalid: preserve the file before looking at
        // fallbacks. If quarantine fails the file stays in place untouched.
        if( m_Options.quarantineCorrupt )
        {
            std::string quarantineError;
            if( RewardSaveRecovery::Quarantine( m_Path, result.quarantinedPath,
                                                quarantineError ) )
            {
                result.message = "main sidecar invalid: " + main.message +
                                 "; quarantined as " + result.quarantinedPath;
            }
            else
            {
                result.message = "main sidecar invalid: " + main.message +
                                 "; quarantine failed: " + quarantineError;
            }
        }
        else
        {
            result.message = "main sidecar invalid: " + main.message;
        }

        if( RewardSaveRecovery::Exists( backup ) )
        {
            const Inspection restored = Inspect( backup, save );
            if( restored.status == RewardSaveLoadStatus::Loaded )
            {
                result.status = RewardSaveLoadStatus::RecoveredFromBackup;
                result.data = restored.data;
                result.sourcePath = backup;
                result.message += "; loaded backup";
                return result;
            }
            result.message += "; backup rejected: " + restored.message;
        }

        if( RewardSaveRecovery::Exists( temporary ) )
        {
            const Inspection recovered = Inspect( temporary, save );
            if( recovered.status == RewardSaveLoadStatus::Loaded )
            {
                result.status = RewardSaveLoadStatus::RecoveredFromTemporary;
                result.data = recovered.data;
                result.sourcePath = temporary;
                result.message += "; loaded temporary";
                return result;
            }
            result.message += "; temporary rejected: " + recovered.message;
        }

        result.status = main.status == RewardSaveLoadStatus::InvalidData
            ? RewardSaveLoadStatus::InvalidData
            : RewardSaveLoadStatus::Corrupt;
        result.sourcePath = m_Path;
        return result;
    }

    RewardSaveWriteResult RewardSaveStore::Save( const RewardSaveData& data,
                                                 const SaveIdentity& save )
    {
        RewardSaveWriteResult result;
        result.path = m_Path;

        if( m_Path.empty() )
        {
            result.error = "empty sidecar path";
            return result;
        }

        std::string error;
        if( !RewardSaveValidator::ValidateIdentity( save, error ) )
        {
            result.error = "invalid save identity: " + error;
            return result;
        }

        RewardSaveData prepared = data;
        prepared.strongSaveBinding = save.hasContentDigest;
        std::string fingerprint;
        if( !RewardSaveValidator::ComputeFingerprint(
                save, prepared.strongSaveBinding, fingerprint, error ) )
        {
            result.error = "cannot compute save fingerprint: " + error;
            return result;
        }
        prepared.saveFingerprint = fingerprint;

        if( !RewardSaveValidator::ValidateData( prepared, error ) )
        {
            result.error = "invalid sidecar data: " + error;
            return result;
        }

        std::string bytes;
        if( !RewardSaveSerializer::Serialize( prepared, bytes, error ) )
        {
            result.error = "cannot serialize sidecar: " + error;
            return result;
        }

        if( RewardSaveRecovery::Exists( m_Path ) )
        {
            const Inspection existing = Inspect( m_Path, save );
            bool mayReplace = existing.status == RewardSaveLoadStatus::Loaded;
            if( existing.status == RewardSaveLoadStatus::Corrupt ||
                existing.status == RewardSaveLoadStatus::InvalidData )
            {
                if( !m_Options.quarantineCorrupt )
                {
                    result.error = "existing sidecar is invalid and quarantine is disabled";
                    return result;
                }
                std::string quarantineError;
                if( !RewardSaveRecovery::Quarantine(
                        m_Path, result.quarantinedPath, quarantineError ) )
                {
                    result.error = "cannot quarantine the invalid sidecar: " +
                                   quarantineError;
                    return result;
                }
                mayReplace = true;
            }
            else if( existing.status == RewardSaveLoadStatus::SaveMismatch )
            {
                if( !m_Options.allowReplaceMismatchedSidecar )
                {
                    result.error = "existing sidecar belongs to another save";
                    return result;
                }
                std::string quarantineError;
                if( !RewardSaveRecovery::Quarantine(
                        m_Path, result.quarantinedPath, quarantineError ) )
                {
                    result.error = "cannot quarantine the mismatched sidecar: " +
                                   quarantineError;
                    return result;
                }
                mayReplace = true;
            }
            else if( existing.status != RewardSaveLoadStatus::Loaded &&
                     existing.status != RewardSaveLoadStatus::Missing )
            {
                result.error = "refusing to replace sidecar: " + existing.message;
                return result;
            }

            if( !mayReplace )
            {
                result.error = "refusing to replace sidecar";
                return result;
            }
        }

        RewardSaveRecoveryOptions recovery;
        recovery.createBackup = m_Options.createBackup;
        recovery.enableDirectorySync = m_Options.enableDirectorySync;
        recovery.faultInjector = m_Options.faultInjector;

        const RewardSaveCommitResult committed = RewardSaveRecovery::Commit(
            m_Path, bytes, recovery, RewardSaveSerializer::kMaxFileSize );
        result.committed = committed.committed;
        result.backupCreated = committed.backupCreated;
        result.directorySynced = committed.directorySynced;
        result.error = committed.error;
        if( !committed.success )
        {
            return result;
        }

        if( m_Options.verifyAfterCommit )
        {
            std::string finalBytes;
            if( !RewardSaveRecovery::ReadFile(
                    m_Path, finalBytes, RewardSaveSerializer::kMaxFileSize,
                    error ) ||
                finalBytes != bytes )
            {
                result.error = "post-commit verification failed: " + error;
                return result;
            }
            const RewardSaveDecodeResult decoded =
                RewardSaveSerializer::Deserialize( finalBytes );
            if( !decoded.IsOk() )
            {
                result.error = "post-commit decode failed: " + decoded.error;
                return result;
            }
            if( !RewardSaveValidator::ValidateData( decoded.data, error ) )
            {
                result.error = "post-commit validation failed: " + error;
                return result;
            }
            if( RewardSaveValidator::CompareBinding( decoded.data, save, error ) !=
                RewardSaveBindingResult::Match )
            {
                result.error = "post-commit binding failed: " + error;
                return result;
            }
        }

        result.success = true;
        return result;
    }
}
