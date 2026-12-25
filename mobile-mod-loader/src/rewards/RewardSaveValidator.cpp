#include "rewards/RewardSaveValidator.h"

#include "util/Sha256.h"

#include <map>
#include <string>

namespace MobileModLoader
{
    namespace
    {
        bool IsLowerHex( const std::string& value )
        {
            for ( std::size_t i = 0; i < value.size(); ++i )
            {
                const char c = value[ i ];
                if( !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) ) )
                {
                    return false;
                }
            }
            return true;
        }

        bool IsCanonicalKey( const std::string& key )
        {
            if( key.size() < 32 ||
                key.size() > RewardSaveSerializer::kMaxCanonicalLength )
            {
                return false;
            }
            if( key.compare( 0, 5, "mml1|" ) != 0 )
            {
                return false;
            }
            for ( std::size_t i = 0; i < key.size(); ++i )
            {
                const unsigned char c = static_cast< unsigned char >( key[ i ] );
                if( c < 0x20 || c == 0x7F )
                {
                    return false;
                }
            }

            const std::size_t reward = key.find( "|reward=", 5 );
            const std::size_t type = key.find( "|type=", reward == std::string::npos
                ? 5 : reward + 8 );
            const std::size_t level = key.find( "|level=", type == std::string::npos
                ? 5 : type + 6 );
            if( reward == std::string::npos || type == std::string::npos ||
                level == std::string::npos )
            {
                return false;
            }
            if( reward == 5 || type <= reward + 8 || level <= type + 6 )
            {
                return false;
            }
            if( level + 7 + 1 != key.size() )
            {
                return false;
            }
            const char levelDigit = key[ key.size() - 1 ];
            return levelDigit >= '1' && levelDigit <= '7';
        }

        bool IsOptionalOpaquePayload( const std::string& payload )
        {
            if( payload.empty() )
            {
                return false;
            }
            const unsigned char type = static_cast< unsigned char >( payload[ 0 ] );
            return type >= 0x02 && type < 0x80 &&
                   payload.size() <= RewardSaveSerializer::kMaxOpaqueRecordLength;
        }
    }

    SaveIdentity::SaveIdentity()
        : magicNumber( 0 ),
          year( 0 ),
          month( 0 ),
          day( 0 ),
          hour( 0 ),
          minute( 0 ),
          second( 0 ),
          level( 0 ),
          mission( 0 ),
          fileSize( 0 ),
          hasContentDigest( false )
    {
    }

    void SaveIdentity::Clear()
    {
        *this = SaveIdentity();
    }

    const std::uint16_t RewardSaveValidator::kSaveGameMagicNumber = 1978;

    bool RewardSaveValidator::ValidateData( const RewardSaveData& data,
                                            std::string& error )
    {
        error.clear();

        if( data.saveFingerprint.size() != 32 ||
            !IsLowerHex( data.saveFingerprint ) )
        {
            error = "save fingerprint must be 32 lowercase hex characters";
            return false;
        }
        if( data.records.size() + data.opaqueEntryRecords.size() >
            RewardSaveSerializer::kMaxRecords )
        {
            error = "too many entry records";
            return false;
        }
        if( data.opaqueDictionaryRecords.size() >
            RewardSaveSerializer::kMaxRecords )
        {
            error = "too many dictionary records";
            return false;
        }

        std::map< std::string, bool > seenIds;
        std::map< std::string, bool > seenCanonical;
        for ( std::size_t i = 0; i < data.records.size(); ++i )
        {
            const RewardSaveRecord& record = data.records[ i ];
            if( !record.id.IsValid() || record.id.GetValue().size() != 32 ||
                !IsLowerHex( record.id.GetValue() ) )
            {
                error = "invalid stable reward id";
                return false;
            }
            if( !IsCanonicalKey( record.id.GetCanonicalKey() ) )
            {
                error = "invalid canonical reward key";
                return false;
            }
            if( StableRewardIdFactory::HashCanonicalKey(
                    record.id.GetCanonicalKey() ) != record.id.GetValue() )
            {
                error = "canonical key does not match the stable reward id";
                return false;
            }
            if( static_cast< unsigned char >( record.state ) > 2 )
            {
                error = "invalid purchase state";
                return false;
            }
            if( seenIds.find( record.id.GetValue() ) != seenIds.end() )
            {
                error = "duplicate stable reward id";
                return false;
            }
            if( seenCanonical.find( record.id.GetCanonicalKey() ) !=
                seenCanonical.end() )
            {
                error = "duplicate canonical reward key";
                return false;
            }
            seenIds[ record.id.GetValue() ] = true;
            seenCanonical[ record.id.GetCanonicalKey() ] = true;
        }

        for ( std::size_t i = 0; i < data.opaqueDictionaryRecords.size(); ++i )
        {
            if( !IsOptionalOpaquePayload( data.opaqueDictionaryRecords[ i ] ) )
            {
                error = "invalid opaque dictionary record";
                return false;
            }
        }
        for ( std::size_t i = 0; i < data.opaqueEntryRecords.size(); ++i )
        {
            if( !IsOptionalOpaquePayload( data.opaqueEntryRecords[ i ] ) )
            {
                error = "invalid opaque entry record";
                return false;
            }
        }
        return true;
    }

    bool RewardSaveValidator::ValidateIdentity( const SaveIdentity& save,
                                                std::string& error )
    {
        error.clear();

        if( save.magicNumber != kSaveGameMagicNumber )
        {
            error = "unexpected save magic number";
            return false;
        }
        if( save.year == 0 )
        {
            error = "invalid save timestamp year";
            return false;
        }
        if( save.month < 1 || save.month > 12 )
        {
            error = "invalid save timestamp month";
            return false;
        }
        if( save.day < 1 || save.day > 31 )
        {
            error = "invalid save timestamp day";
            return false;
        }
        if( save.hour > 23 || save.minute > 59 || save.second > 59 )
        {
            error = "invalid save timestamp time";
            return false;
        }
        if( save.level > 7 )
        {
            error = "invalid save level";
            return false;
        }
        if( save.fileSize == 0 )
        {
            error = "invalid save file size";
            return false;
        }
        if( save.hasContentDigest )
        {
            if( save.contentDigest.size() != 64 ||
                !IsLowerHex( save.contentDigest ) )
            {
                error = "save content digest must be 64 lowercase hex characters";
                return false;
            }
        }
        return true;
    }

    bool RewardSaveValidator::ComputeFingerprint( const SaveIdentity& save,
                                                  bool includeContentDigest,
                                                  std::string& out,
                                                  std::string& error )
    {
        out.clear();
        if( !ValidateIdentity( save, error ) )
        {
            return false;
        }
        if( includeContentDigest && !save.hasContentDigest )
        {
            error = "content digest is required for a strong save binding";
            return false;
        }

        std::string material;
        material += "MMLE-SAVE-FINGERPRINT-1\n";
        material += "magic=" + std::to_string( save.magicNumber ) + "\n";
        material += "timestamp=" + std::to_string( save.year ) + "-" +
                    std::to_string( save.month ) + "-" +
                    std::to_string( save.day ) + "T" +
                    std::to_string( save.hour ) + ":" +
                    std::to_string( save.minute ) + ":" +
                    std::to_string( save.second ) + "\n";
        material += "level=" + std::to_string( save.level ) + "\n";
        material += "mission=" + std::to_string( save.mission ) + "\n";
        material += "fileSize=" + std::to_string( save.fileSize ) + "\n";
        material += includeContentDigest
            ? "content=" + save.contentDigest + "\n"
            : "content=metadata-only\n";

        // SHA-256 truncated to 128 bits, matching StableRewardId's storage size.
        out = Sha256::HashString( material ).substr( 0, 32 );
        return true;
    }

    RewardSaveBindingResult RewardSaveValidator::CompareBinding(
        const RewardSaveData& data,
        const SaveIdentity& save,
        std::string& error )
    {
        error.clear();

        if( data.strongSaveBinding && !save.hasContentDigest )
        {
            error = "sidecar requires a save content digest";
            return RewardSaveBindingResult::Unverifiable;
        }

        std::string expected;
        if( !ComputeFingerprint( save, data.strongSaveBinding, expected, error ) )
        {
            return RewardSaveBindingResult::InvalidIdentity;
        }
        if( expected != data.saveFingerprint )
        {
            error = "sidecar fingerprint does not match this save";
            return RewardSaveBindingResult::Mismatch;
        }
        return RewardSaveBindingResult::Match;
    }
}
