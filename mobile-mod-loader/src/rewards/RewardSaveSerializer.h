#ifndef MOBILE_MOD_LOADER_REWARD_SAVE_SERIALIZER_H
#define MOBILE_MOD_LOADER_REWARD_SAVE_SERIALIZER_H

#include "rewards/StableRewardId.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Purchase state stored per stable identifier. The values are part of the
    // on-disk format and must never be renumbered.
    enum class RewardPurchaseState : std::uint8_t
    {
        Locked = 0,
        Unlocked = 1,
        Purchased = 2
    };

    struct RewardSaveRecord
    {
        RewardSaveRecord();
        RewardSaveRecord( const StableRewardId& id, RewardPurchaseState state );

        StableRewardId id;
        RewardPurchaseState state;
    };

    // Logical content of one <save>.mmlext file. The dictionary is derived from
    // `records` when serializing, so every purchase always has its canonical
    // key available. Opaque records belong to future minor revisions and are
    // preserved byte-for-byte even when this build does not understand them.
    struct RewardSaveData
    {
        RewardSaveData();

        void Clear();

        bool strongSaveBinding;
        std::string saveFingerprint; // 32 lowercase hex characters (128 bits)
        std::vector< RewardSaveRecord > records;
        std::vector< std::string > opaqueDictionaryRecords;
        std::vector< std::string > opaqueEntryRecords;
    };

    enum class RewardSaveDecodeStatus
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
        UnsupportedCriticalRecord,
        TrailingData
    };

    struct RewardSaveDecodeResult
    {
        RewardSaveDecodeResult();

        RewardSaveDecodeStatus status;
        RewardSaveData data;
        std::string error;

        bool IsOk() const;
    };

    // Binary format "MMLE" version 1. All integers are little-endian; this
    // code writes and reads them byte by byte so the layout does not depend on
    // the host ABI or structure padding.
    class RewardSaveSerializer
    {
    public:
        static const std::uint16_t kFormatVersion;
        static const std::size_t kHeaderSize;
        static const std::size_t kFooterSize;
        static const std::size_t kFingerprintBytes;
        static const std::size_t kIdBytes;
        static const std::uint32_t kFlagStrongSaveBinding;
        static const std::uint32_t kKnownFlags;
        static const std::size_t kMaxFileSize;
        static const std::size_t kMaxRecords;
        static const std::size_t kMaxCanonicalLength;
        static const std::size_t kMaxOpaqueRecordLength;

        // CRC-32/ISO-HDLC ("123456789" -> 0xCBF43926).
        static std::uint32_t Crc32( const std::string& bytes );

        // Validates uniqueness/size preconditions that the binary layout
        // itself cannot represent, then emits a deterministic file: records
        // are sorted by stable id, so load order never changes the bytes.
        static bool Serialize( const RewardSaveData& data,
                               std::string& out,
                               std::string& error );

        // Structural decoding: magic, version, sizes, CRC and TLV framing.
        // Semantic consistency (canonical key shape, duplicate ids, binding)
        // belongs to RewardSaveValidator.
        static RewardSaveDecodeResult Deserialize( const std::string& bytes );

    private:
        RewardSaveSerializer();
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_SAVE_SERIALIZER_H
