#ifndef MOBILE_MOD_LOADER_REWARD_SAVE_VALIDATOR_H
#define MOBILE_MOD_LOADER_REWARD_SAVE_VALIDATOR_H

#include "rewards/RewardSaveSerializer.h"

#include <cstdint>
#include <string>

namespace MobileModLoader
{
    // Metadata copied from SaveGameInfoData without modifying the save. The
    // content digest is optional and, when present, is a SHA-256 of the whole
    // save file; it turns the metadata fingerprint into a strong binding.
    struct SaveIdentity
    {
        SaveIdentity();

        std::uint16_t magicNumber;
        std::uint16_t year;
        std::uint8_t month;
        std::uint8_t day;
        std::uint8_t hour;
        std::uint8_t minute;
        std::uint8_t second;
        std::uint8_t level;
        std::uint8_t mission;
        std::uint32_t fileSize;
        bool hasContentDigest;
        std::string contentDigest; // 64 lowercase hex characters

        void Clear();
    };

    enum class RewardSaveBindingResult
    {
        Match,
        Mismatch,
        Unverifiable, // the sidecar needs a content digest the caller did not supply
        InvalidIdentity
    };

    class RewardSaveValidator
    {
    public:
        static const std::uint16_t kSaveGameMagicNumber;

        // Semantic checks that the binary decoder cannot express: canonical
        // key shape, unique identity, valid states and bounded sizes.
        static bool ValidateData( const RewardSaveData& data, std::string& error );

        static bool ValidateIdentity( const SaveIdentity& save, std::string& error );

        // The fingerprint is SHA-256 truncated to 128 bits. When
        // `includeContentDigest` is true the digest is part of the input;
        // otherwise only SaveGameInfoData metadata is used.
        static bool ComputeFingerprint( const SaveIdentity& save,
                                        bool includeContentDigest,
                                        std::string& out,
                                        std::string& error );

        // Recomputes the fingerprint in the same mode the sidecar was written
        // with and compares it. A strong sidecar cannot be verified without a
        // content digest; it is reported as Unverifiable instead of matching
        // by metadata alone.
        static RewardSaveBindingResult CompareBinding(
            const RewardSaveData& data,
            const SaveIdentity& save,
            std::string& error );
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_SAVE_VALIDATOR_H
