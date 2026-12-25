#ifndef MOBILE_MOD_LOADER_CUSTOM_SAVE_DATA_STORE_H
#define MOBILE_MOD_LOADER_CUSTOM_SAVE_DATA_STORE_H

#include "rewards/RewardSaveRecovery.h"
#include "rewards/RewardSaveValidator.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace MobileModLoader
{
    struct CustomSaveDataEntry;

    enum class CustomSaveDataLoadStatus
    {
        Missing,
        Loaded,
        RecoveredFromBackup,
        RecoveredFromTemporary,
        Corrupt,
        UnsupportedVersion,
        SaveMismatch,
        InvalidSaveIdentity,
        InvalidData,
        IoError
    };

    struct CustomSaveDataLoadResult
    {
        CustomSaveDataLoadResult();

        CustomSaveDataLoadStatus status;
        std::vector< CustomSaveDataEntry > entries;
        std::string message;
        std::string sourcePath;
        std::string quarantinedPath;

        bool HasUsableData() const;
    };

    struct CustomSaveDataWriteResult
    {
        CustomSaveDataWriteResult();

        bool success;
        bool committed;
        bool backupCreated;
        bool directorySynced;
        std::string error;
        std::string path;
        std::string quarantinedPath;
    };

    enum class CustomSaveDataDecodeStatus
    {
        Ok,
        Empty,
        TooSmall,
        TooLarge,
        BadMagic,
        UnsupportedVersion,
        UnsupportedFlags,
        BadHeader,
        SizeMismatch,
        BadCrc,
        BadRecord,
        TruncatedRecord,
        DuplicateRecord,
        TrailingData
    };

    struct CustomSaveDataDecodeResult
    {
        CustomSaveDataDecodeResult();

        CustomSaveDataDecodeStatus status;
        std::vector< CustomSaveDataEntry > entries;
        std::string error;

        bool IsOk() const;
    };

    // Binary format "MMLD" version 1. Layout is little-endian and independent
    // of host struct padding:
    //   magic[4] "MMLD", version u16, flags u16,
    //   recordCount u32, payloadLength u32, fingerprint[32],
    //   payload (nameLen u16, valueLen u32, name bytes, value bytes)*,
    //   crc32 u32 over all previous bytes.
    // The 32-byte fingerprint is the weak metadata fingerprint produced by
    // RewardSaveValidator::ComputeFingerprint (same binding as .mmlext).
    class CustomSaveDataStore
    {
    public:
        static const std::uint16_t kFormatVersion;
        static const std::size_t kHeaderSize;
        static const std::size_t kFooterSize;
        static const std::size_t kFingerprintSize;
        static const std::size_t kMaxFileSize;
        static const std::size_t kMaxEntries;
        static const std::size_t kMaxNameLength;
        static const std::size_t kMaxValueLength;

        static std::string SidecarPathForSave( const std::string& savePath );

        static std::uint32_t Crc32( const std::string& bytes );

        static bool ValidateEntries(
            const std::vector< CustomSaveDataEntry >& entries,
            std::string& error );

        static bool Serialize( const std::vector< CustomSaveDataEntry >& entries,
                               const SaveIdentity& save,
                               std::string& bytes,
                               std::string& error );

        static CustomSaveDataDecodeResult Deserialize(
            const std::string& bytes );

        static CustomSaveDataLoadResult LoadFile(
            const std::string& sidecarPath,
            const SaveIdentity& save );

        static CustomSaveDataWriteResult SaveFile(
            const std::string& sidecarPath,
            const std::vector< CustomSaveDataEntry >& entries,
            const SaveIdentity& save );
    };
}

#endif // MOBILE_MOD_LOADER_CUSTOM_SAVE_DATA_STORE_H
