#include "rewards/RewardSaveSerializer.h"

#include <algorithm>
#include <cstring>
#include <map>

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

        bool IsId( const std::string& value )
        {
            return value.size() == 32 && IsLowerHex( value );
        }

        void PutU16( std::string& out, std::uint16_t value )
        {
            out += static_cast< char >( value & 0xFF );
            out += static_cast< char >( ( value >> 8 ) & 0xFF );
        }

        void PutU32( std::string& out, std::uint32_t value )
        {
            out += static_cast< char >( value & 0xFF );
            out += static_cast< char >( ( value >> 8 ) & 0xFF );
            out += static_cast< char >( ( value >> 16 ) & 0xFF );
            out += static_cast< char >( ( value >> 24 ) & 0xFF );
        }

        void SetU32( std::string& out, std::size_t offset, std::uint32_t value )
        {
            out[ offset + 0 ] = static_cast< char >( value & 0xFF );
            out[ offset + 1 ] = static_cast< char >( ( value >> 8 ) & 0xFF );
            out[ offset + 2 ] = static_cast< char >( ( value >> 16 ) & 0xFF );
            out[ offset + 3 ] = static_cast< char >( ( value >> 24 ) & 0xFF );
        }

        bool ReadU16( const std::string& bytes, std::size_t offset,
                      std::uint16_t& value )
        {
            if( offset + 2 > bytes.size() )
            {
                return false;
            }
            value = static_cast< std::uint16_t >(
                static_cast< unsigned char >( bytes[ offset ] ) |
                ( static_cast< unsigned char >( bytes[ offset + 1 ] ) << 8 ) );
            return true;
        }

        bool ReadU32( const std::string& bytes, std::size_t offset,
                      std::uint32_t& value )
        {
            if( offset + 4 > bytes.size() )
            {
                return false;
            }
            value = static_cast< std::uint32_t >( bytes[ offset ] ) & 0xFF;
            value |= ( static_cast< std::uint32_t >( bytes[ offset + 1 ] ) & 0xFF ) << 8;
            value |= ( static_cast< std::uint32_t >( bytes[ offset + 2 ] ) & 0xFF ) << 16;
            value |= ( static_cast< std::uint32_t >( bytes[ offset + 3 ] ) & 0xFF ) << 24;
            return true;
        }

        bool HexToBytes( const std::string& hex, std::string& out )
        {
            out.clear();
            if( hex.size() % 2 != 0 || !IsLowerHex( hex ) )
            {
                return false;
            }
            for ( std::size_t i = 0; i < hex.size(); i += 2 )
            {
                const char high = hex[ i ];
                const char low = hex[ i + 1 ];
                const int highValue = high <= '9' ? high - '0' : high - 'a' + 10;
                const int lowValue = low <= '9' ? low - '0' : low - 'a' + 10;
                out += static_cast< char >( ( highValue << 4 ) | lowValue );
            }
            return true;
        }

        std::string BytesToHex( const std::string& bytes )
        {
            static const char digits[] = "0123456789abcdef";
            std::string hex;
            hex.reserve( bytes.size() * 2 );
            for ( std::size_t i = 0; i < bytes.size(); ++i )
            {
                const unsigned char c = static_cast< unsigned char >( bytes[ i ] );
                hex += digits[ c >> 4 ];
                hex += digits[ c & 0x0F ];
            }
            return hex;
        }

        bool RecordPayloadIsOptional( const std::string& payload )
        {
            if( payload.empty() )
            {
                return false;
            }
            const unsigned char type = static_cast< unsigned char >( payload[ 0 ] );
            return type >= 0x02 && type < 0x80;
        }

        bool AppendOpaqueRecords( const std::vector< std::string >& records,
                                  std::string& out,
                                  std::string& error )
        {
            for ( std::size_t i = 0; i < records.size(); ++i )
            {
                const std::string& payload = records[ i ];
                if( !RecordPayloadIsOptional( payload ) )
                {
                    error = "opaque record must have an unknown optional type";
                    return false;
                }
                if( payload.size() > RewardSaveSerializer::kMaxOpaqueRecordLength )
                {
                    error = "opaque record is too large";
                    return false;
                }
                PutU16( out, static_cast< std::uint16_t >( payload.size() ) );
                out += payload;
            }
            return true;
        }

        bool CompareRecords( const RewardSaveRecord& a, const RewardSaveRecord& b )
        {
            return a.id.GetValue() < b.id.GetValue();
        }
    }

    RewardSaveRecord::RewardSaveRecord()
        : state( RewardPurchaseState::Locked )
    {
    }

    RewardSaveRecord::RewardSaveRecord( const StableRewardId& id,
                                        RewardPurchaseState state )
        : id( id ), state( state )
    {
    }

    RewardSaveData::RewardSaveData()
        : strongSaveBinding( false )
    {
    }

    void RewardSaveData::Clear()
    {
        strongSaveBinding = false;
        saveFingerprint.clear();
        records.clear();
        opaqueDictionaryRecords.clear();
        opaqueEntryRecords.clear();
    }

    RewardSaveDecodeResult::RewardSaveDecodeResult()
        : status( RewardSaveDecodeStatus::Ok )
    {
    }

    bool RewardSaveDecodeResult::IsOk() const
    {
        return status == RewardSaveDecodeStatus::Ok;
    }

    const std::uint16_t RewardSaveSerializer::kFormatVersion = 1;
    const std::size_t RewardSaveSerializer::kHeaderSize = 64;
    const std::size_t RewardSaveSerializer::kFooterSize = 4;
    const std::size_t RewardSaveSerializer::kFingerprintBytes = 16;
    const std::size_t RewardSaveSerializer::kIdBytes = 32;
    const std::uint32_t RewardSaveSerializer::kFlagStrongSaveBinding = 0x00000001;
    const std::uint32_t RewardSaveSerializer::kKnownFlags = 0x00000001;
    const std::size_t RewardSaveSerializer::kMaxFileSize = 1024 * 1024;
    const std::size_t RewardSaveSerializer::kMaxRecords = 8192;
    const std::size_t RewardSaveSerializer::kMaxCanonicalLength = 256;
    const std::size_t RewardSaveSerializer::kMaxOpaqueRecordLength = 1024;

    std::uint32_t RewardSaveSerializer::Crc32( const std::string& bytes )
    {
        static std::uint32_t table[ 256 ];
        static bool initialized = false;
        if( !initialized )
        {
            for ( std::uint32_t i = 0; i < 256; ++i )
            {
                std::uint32_t value = i;
                for ( int bit = 0; bit < 8; ++bit )
                {
                    value = ( value & 1 ) != 0
                        ? ( value >> 1 ) ^ 0xEDB88320u
                        : value >> 1;
                }
                table[ i ] = value;
            }
            initialized = true;
        }

        std::uint32_t crc = 0xFFFFFFFFu;
        for ( std::size_t i = 0; i < bytes.size(); ++i )
        {
            const unsigned char c = static_cast< unsigned char >( bytes[ i ] );
            crc = table[ ( crc ^ c ) & 0xFF ] ^ ( crc >> 8 );
        }
        return crc ^ 0xFFFFFFFFu;
    }

    bool RewardSaveSerializer::Serialize( const RewardSaveData& data,
                                          std::string& out,
                                          std::string& error )
    {
        out.clear();
        error.clear();

        std::string fingerprint;
        if( !HexToBytes( data.saveFingerprint, fingerprint ) ||
            fingerprint.size() != kFingerprintBytes )
        {
            error = "save fingerprint must be 32 lowercase hex characters";
            return false;
        }
        if( data.records.size() + data.opaqueEntryRecords.size() > kMaxRecords )
        {
            error = "too many entry records";
            return false;
        }
        if( data.opaqueDictionaryRecords.size() > kMaxRecords )
        {
            error = "too many dictionary records";
            return false;
        }

        std::vector< RewardSaveRecord > sorted = data.records;
        std::sort( sorted.begin(), sorted.end(), CompareRecords );
        for ( std::size_t i = 0; i < sorted.size(); ++i )
        {
            const StableRewardId& id = sorted[ i ].id;
            if( !id.IsValid() || !IsId( id.GetValue() ) ||
                id.GetCanonicalKey().empty() )
            {
                error = "invalid stable reward id";
                return false;
            }
            if( id.GetCanonicalKey().size() > kMaxCanonicalLength )
            {
                error = "canonical key is too long";
                return false;
            }
            if( static_cast< unsigned char >( sorted[ i ].state ) > 2 )
            {
                error = "invalid purchase state";
                return false;
            }
            if( i > 0 && sorted[ i - 1 ].id.GetValue() == id.GetValue() )
            {
                error = "duplicate stable reward id";
                return false;
            }
            if( i > 0 &&
                sorted[ i - 1 ].id.GetCanonicalKey() == id.GetCanonicalKey() )
            {
                error = "duplicate canonical reward key";
                return false;
            }
        }

        std::string dictionary;
        for ( std::size_t i = 0; i < sorted.size(); ++i )
        {
            const std::string& id = sorted[ i ].id.GetValue();
            const std::string& canonical = sorted[ i ].id.GetCanonicalKey();
            PutU16( dictionary, static_cast< std::uint16_t >( 4 + id.size() + canonical.size() ) );
            dictionary += static_cast< char >( 0x01 ); // dictionary record
            dictionary += static_cast< char >( static_cast< unsigned char >( id.size() ) );
            PutU16( dictionary, static_cast< std::uint16_t >( canonical.size() ) );
            dictionary += id;
            dictionary += canonical;
        }
        if( !AppendOpaqueRecords( data.opaqueDictionaryRecords, dictionary, error ) )
        {
            return false;
        }

        std::string entries;
        for ( std::size_t i = 0; i < sorted.size(); ++i )
        {
            PutU16( entries, 35 );
            entries += static_cast< char >( 0x01 ); // purchase record
            entries += static_cast< char >( static_cast< unsigned char >( sorted[ i ].state ) );
            entries += static_cast< char >( kIdBytes );
            entries += sorted[ i ].id.GetValue();
        }
        if( !AppendOpaqueRecords( data.opaqueEntryRecords, entries, error ) )
        {
            return false;
        }

        const std::size_t dictionaryCount =
            sorted.size() + data.opaqueDictionaryRecords.size();
        const std::size_t entryCount =
            sorted.size() + data.opaqueEntryRecords.size();
        const std::size_t totalSize = kHeaderSize + dictionary.size() +
            entries.size() + kFooterSize;
        if( totalSize > kMaxFileSize )
        {
            error = "sidecar exceeds the maximum file size";
            return false;
        }

        out.reserve( totalSize );
        out += "MMLE";
        PutU16( out, kFormatVersion );
        PutU16( out, static_cast< std::uint16_t >( kHeaderSize ) );
        PutU32( out, data.strongSaveBinding ? kFlagStrongSaveBinding : 0 );
        out += fingerprint;
        PutU32( out, static_cast< std::uint32_t >( dictionaryCount ) );
        PutU32( out, static_cast< std::uint32_t >( dictionary.size() ) );
        PutU32( out, static_cast< std::uint32_t >( entryCount ) );
        PutU32( out, static_cast< std::uint32_t >( entries.size() ) );
        PutU32( out, 0 ); // CRC placeholder
        PutU32( out, static_cast< std::uint32_t >( totalSize ) );
        PutU32( out, 0 );
        PutU32( out, 0 );
        PutU32( out, 0 );
        out += dictionary;
        out += entries;

        const std::uint32_t crc = Crc32( out );
        SetU32( out, 44, crc );
        PutU32( out, crc );

        return true;
    }

    RewardSaveDecodeResult RewardSaveSerializer::Deserialize( const std::string& bytes )
    {
        RewardSaveDecodeResult result;

        if( bytes.empty() )
        {
            result.status = RewardSaveDecodeStatus::Empty;
            result.error = "empty sidecar";
            return result;
        }
        if( bytes.size() < kHeaderSize + kFooterSize )
        {
            result.status = RewardSaveDecodeStatus::TooSmall;
            result.error = "sidecar is smaller than the header and footer";
            return result;
        }
        if( bytes.size() > kMaxFileSize )
        {
            result.status = RewardSaveDecodeStatus::TooLarge;
            result.error = "sidecar exceeds the maximum file size";
            return result;
        }
        if( bytes.compare( 0, 4, "MMLE" ) != 0 )
        {
            result.status = RewardSaveDecodeStatus::BadMagic;
            result.error = "bad sidecar magic";
            return result;
        }

        std::uint16_t version = 0;
        std::uint16_t headerSize = 0;
        std::uint32_t flags = 0;
        std::uint32_t dictionaryCount = 0;
        std::uint32_t dictionaryBytes = 0;
        std::uint32_t entryCount = 0;
        std::uint32_t entryBytes = 0;
        std::uint32_t headerCrc = 0;
        std::uint32_t totalSize = 0;
        std::uint32_t reserved0 = 0;
        std::uint32_t reserved1 = 0;
        std::uint32_t reserved2 = 0;
        if( !ReadU16( bytes, 4, version ) ||
            !ReadU16( bytes, 6, headerSize ) ||
            !ReadU32( bytes, 8, flags ) ||
            !ReadU32( bytes, 28, dictionaryCount ) ||
            !ReadU32( bytes, 32, dictionaryBytes ) ||
            !ReadU32( bytes, 36, entryCount ) ||
            !ReadU32( bytes, 40, entryBytes ) ||
            !ReadU32( bytes, 44, headerCrc ) ||
            !ReadU32( bytes, 48, totalSize ) ||
            !ReadU32( bytes, 52, reserved0 ) ||
            !ReadU32( bytes, 56, reserved1 ) ||
            !ReadU32( bytes, 60, reserved2 ) )
        {
            result.status = RewardSaveDecodeStatus::TooSmall;
            result.error = "truncated sidecar header";
            return result;
        }

        if( version != kFormatVersion )
        {
            result.status = RewardSaveDecodeStatus::UnsupportedVersion;
            result.error = "unsupported sidecar format version";
            return result;
        }
        if( headerSize != kHeaderSize || reserved0 != 0 || reserved1 != 0 ||
            reserved2 != 0 )
        {
            result.status = RewardSaveDecodeStatus::BadHeader;
            result.error = "invalid sidecar header";
            return result;
        }
        if( ( flags & ~kKnownFlags ) != 0 )
        {
            result.status = RewardSaveDecodeStatus::UnsupportedFlags;
            result.error = "unsupported sidecar flags";
            return result;
        }
        if( totalSize != bytes.size() )
        {
            result.status = RewardSaveDecodeStatus::SizeMismatch;
            result.error = "sidecar size does not match its header";
            return result;
        }
        if( static_cast< std::uint64_t >( kHeaderSize ) + dictionaryBytes +
                entryBytes + kFooterSize != bytes.size() )
        {
            result.status = RewardSaveDecodeStatus::SizeMismatch;
            result.error = "sidecar section sizes do not match the file size";
            return result;
        }
        if( dictionaryBytes > bytes.size() || entryBytes > bytes.size() )
        {
            result.status = RewardSaveDecodeStatus::SizeMismatch;
            result.error = "sidecar section is out of bounds";
            return result;
        }

        std::uint32_t footerCrc = 0;
        if( !ReadU32( bytes, bytes.size() - kFooterSize, footerCrc ) )
        {
            result.status = RewardSaveDecodeStatus::TooSmall;
            result.error = "truncated sidecar footer";
            return result;
        }
        if( footerCrc != headerCrc )
        {
            result.status = RewardSaveDecodeStatus::BadCrc;
            result.error = "sidecar header and footer CRCs differ";
            return result;
        }
        std::string checked = bytes.substr( 0, bytes.size() - kFooterSize );
        SetU32( checked, 44, 0 );
        if( Crc32( checked ) != headerCrc )
        {
            result.status = RewardSaveDecodeStatus::BadCrc;
            result.error = "sidecar CRC mismatch";
            return result;
        }

        result.data.strongSaveBinding =
            ( flags & kFlagStrongSaveBinding ) != 0;
        result.data.saveFingerprint = BytesToHex( bytes.substr( 12, kFingerprintBytes ) );

        std::map< std::string, std::string > canonicalById;
        std::map< std::string, std::string > idByCanonical;
        const std::size_t dictionaryEnd = kHeaderSize + dictionaryBytes;
        std::size_t offset = kHeaderSize;
        std::uint32_t seenDictionaryRecords = 0;
        while( offset < dictionaryEnd )
        {
            std::uint16_t recordLength = 0;
            if( !ReadU16( bytes, offset, recordLength ) || recordLength == 0 ||
                offset + 2 + recordLength > dictionaryEnd )
            {
                result.status = RewardSaveDecodeStatus::BadRecord;
                result.error = "malformed dictionary record";
                return result;
            }
            const std::size_t payloadStart = offset + 2;
            const unsigned char type =
                static_cast< unsigned char >( bytes[ payloadStart ] );
            if( type == 0x01 )
            {
                if( recordLength < 36 )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "truncated dictionary record";
                    return result;
                }
                const unsigned char idLength =
                    static_cast< unsigned char >( bytes[ payloadStart + 1 ] );
                std::uint16_t canonicalLength = 0;
                if( !ReadU16( bytes, payloadStart + 2, canonicalLength ) )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "truncated dictionary record";
                    return result;
                }
                if( idLength != kIdBytes || canonicalLength == 0 ||
                    canonicalLength > kMaxCanonicalLength ||
                    recordLength != 4 + idLength + canonicalLength )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid dictionary record sizes";
                    return result;
                }
                const std::string id =
                    bytes.substr( payloadStart + 4, idLength );
                const std::string canonical =
                    bytes.substr( payloadStart + 4 + idLength, canonicalLength );
                if( !IsId( id ) )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid dictionary identifier";
                    return result;
                }
                if( canonicalById.find( id ) != canonicalById.end() )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "duplicate dictionary identifier";
                    return result;
                }
                if( idByCanonical.find( canonical ) != idByCanonical.end() )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "duplicate canonical key in dictionary";
                    return result;
                }
                canonicalById[ id ] = canonical;
                idByCanonical[ canonical ] = id;
            }
            else
            {
                if( type >= 0x80 )
                {
                    result.status =
                        RewardSaveDecodeStatus::UnsupportedCriticalRecord;
                    result.error = "unsupported critical dictionary record";
                    return result;
                }
                if( type < 0x02 )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid dictionary record type";
                    return result;
                }
                if( recordLength > kMaxOpaqueRecordLength )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "oversized dictionary record";
                    return result;
                }
                result.data.opaqueDictionaryRecords.push_back(
                    bytes.substr( payloadStart, recordLength ) );
            }
            ++seenDictionaryRecords;
            offset = payloadStart + recordLength;
        }
        if( offset != dictionaryEnd ||
            seenDictionaryRecords != dictionaryCount )
        {
            result.status = RewardSaveDecodeStatus::BadRecord;
            result.error = "dictionary record count mismatch";
            return result;
        }

        const std::size_t entryEnd = dictionaryEnd + entryBytes;
        offset = dictionaryEnd;
        std::uint32_t seenEntryRecords = 0;
        std::map< std::string, bool > seenEntryIds;
        while( offset < entryEnd )
        {
            std::uint16_t recordLength = 0;
            if( !ReadU16( bytes, offset, recordLength ) || recordLength == 0 ||
                offset + 2 + recordLength > entryEnd )
            {
                result.status = RewardSaveDecodeStatus::BadRecord;
                result.error = "malformed entry record";
                return result;
            }
            const std::size_t payloadStart = offset + 2;
            const unsigned char type =
                static_cast< unsigned char >( bytes[ payloadStart ] );
            if( type == 0x01 )
            {
                if( recordLength != 35 )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid purchase record size";
                    return result;
                }
                const unsigned char state =
                    static_cast< unsigned char >( bytes[ payloadStart + 1 ] );
                const unsigned char idLength =
                    static_cast< unsigned char >( bytes[ payloadStart + 2 ] );
                if( state > 2 || idLength != kIdBytes )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid purchase record";
                    return result;
                }
                const std::string id =
                    bytes.substr( payloadStart + 3, idLength );
                if( !IsId( id ) )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid purchase identifier";
                    return result;
                }
                const std::map< std::string, std::string >::const_iterator it =
                    canonicalById.find( id );
                if( it == canonicalById.end() )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "purchase identifier is missing from the dictionary";
                    return result;
                }
                StableRewardId stableId;
                if( !StableRewardIdFactory::Restore( id, it->second, stableId ) )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "purchase identifier does not match its canonical key";
                    return result;
                }
                if( seenEntryIds.find( id ) != seenEntryIds.end() )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "duplicate purchase identifier";
                    return result;
                }
                seenEntryIds[ id ] = true;
                result.data.records.push_back( RewardSaveRecord(
                    stableId, static_cast< RewardPurchaseState >( state ) ) );
            }
            else
            {
                if( type >= 0x80 )
                {
                    result.status =
                        RewardSaveDecodeStatus::UnsupportedCriticalRecord;
                    result.error = "unsupported critical entry record";
                    return result;
                }
                if( type < 0x02 )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "invalid entry record type";
                    return result;
                }
                if( recordLength > kMaxOpaqueRecordLength )
                {
                    result.status = RewardSaveDecodeStatus::BadRecord;
                    result.error = "oversized entry record";
                    return result;
                }
                result.data.opaqueEntryRecords.push_back(
                    bytes.substr( payloadStart, recordLength ) );
            }
            ++seenEntryRecords;
            offset = payloadStart + recordLength;
        }
        if( offset != entryEnd || seenEntryRecords != entryCount )
        {
            result.status = RewardSaveDecodeStatus::BadRecord;
            result.error = "entry record count mismatch";
            return result;
        }

        result.status = RewardSaveDecodeStatus::Ok;
        return result;
    }
}
