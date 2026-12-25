#include "saves/CustomSaveDataStore.h"

#include "MobileModLoader.h"
#include "util/PathUtils.h"

#include <algorithm>
#include <map>

namespace MobileModLoader
{
    CustomSaveDataEntry::CustomSaveDataEntry()
    {
    }

    CustomSaveDataEntry::CustomSaveDataEntry( const std::string& entryName,
                                              const std::string& entryValue )
        : name( entryName ),
          value( entryValue )
    {
    }

    namespace
    {
        void AppendU16( std::string& out, unsigned int value )
        {
            out.push_back( static_cast< char >( value & 0xFFu ) );
            out.push_back( static_cast< char >( ( value >> 8 ) & 0xFFu ) );
        }

        void AppendU32( std::string& out, unsigned int value )
        {
            out.push_back( static_cast< char >( value & 0xFFu ) );
            out.push_back( static_cast< char >( ( value >> 8 ) & 0xFFu ) );
            out.push_back( static_cast< char >( ( value >> 16 ) & 0xFFu ) );
            out.push_back( static_cast< char >( ( value >> 24 ) & 0xFFu ) );
        }

        unsigned int ReadU16( const std::string& bytes, std::size_t offset )
        {
            return static_cast< unsigned int >(
                       static_cast< unsigned char >( bytes[ offset ] ) ) |
                   ( static_cast< unsigned int >(
                         static_cast< unsigned char >( bytes[ offset + 1 ] ) )
                     << 8 );
        }

        unsigned int ReadU32( const std::string& bytes, std::size_t offset )
        {
            return static_cast< unsigned int >(
                       static_cast< unsigned char >( bytes[ offset ] ) ) |
                   ( static_cast< unsigned int >(
                         static_cast< unsigned char >( bytes[ offset + 1 ] ) )
                     << 8 ) |
                   ( static_cast< unsigned int >(
                         static_cast< unsigned char >( bytes[ offset + 2 ] ) )
                     << 16 ) |
                   ( static_cast< unsigned int >(
                         static_cast< unsigned char >( bytes[ offset + 3 ] ) )
                     << 24 );
        }

        bool IsValidEntryName( const std::string& name )
        {
            if( name.empty() ||
                name.size() > CustomSaveDataStore::kMaxNameLength )
            {
                return false;
            }
            for( std::size_t i = 0; i < name.size(); ++i )
            {
                const unsigned char c = static_cast< unsigned char >( name[ i ] );
                if( c < 0x20 || c == 0x7F )
                {
                    return false;
                }
            }
            return true;
        }

        bool BuildFingerprint( const SaveIdentity& save,
                               std::string& fingerprint,
                               std::string& error )
        {
            if( !RewardSaveValidator::ComputeFingerprint(
                    save, false, fingerprint, error ) )
            {
                return false;
            }
            return fingerprint.size() == CustomSaveDataStore::kFingerprintSize;
        }

        struct EntryLess
        {
            bool operator()( const CustomSaveDataEntry& a,
                             const CustomSaveDataEntry& b ) const
            {
                return a.name < b.name;
            }
        };
    }

    CustomSaveDataLoadResult::CustomSaveDataLoadResult()
        : status( CustomSaveDataLoadStatus::Missing )
    {
    }

    bool CustomSaveDataLoadResult::HasUsableData() const
    {
        return status == CustomSaveDataLoadStatus::Loaded ||
               status == CustomSaveDataLoadStatus::RecoveredFromBackup ||
               status == CustomSaveDataLoadStatus::RecoveredFromTemporary;
    }

    CustomSaveDataWriteResult::CustomSaveDataWriteResult()
        : success( false ),
          committed( false ),
          backupCreated( false ),
          directorySynced( false )
    {
    }

    CustomSaveDataDecodeResult::CustomSaveDataDecodeResult()
        : status( CustomSaveDataDecodeStatus::Empty )
    {
    }

    bool CustomSaveDataDecodeResult::IsOk() const
    {
        return status == CustomSaveDataDecodeStatus::Ok;
    }

    const std::uint16_t CustomSaveDataStore::kFormatVersion = 1;
    const std::size_t CustomSaveDataStore::kHeaderSize = 48;
    const std::size_t CustomSaveDataStore::kFooterSize = 4;
    const std::size_t CustomSaveDataStore::kFingerprintSize = 32;
    const std::size_t CustomSaveDataStore::kMaxFileSize = 1024 * 1024;
    const std::size_t CustomSaveDataStore::kMaxEntries = 1024;
    const std::size_t CustomSaveDataStore::kMaxNameLength = 255;
    const std::size_t CustomSaveDataStore::kMaxValueLength = 65536;

    std::string CustomSaveDataStore::SidecarPathForSave(
        const std::string& savePath )
    {
        if( savePath.empty() )
        {
            return std::string();
        }
        if( PathUtils::EndsWithCaseInsensitive( savePath, ".mmldata" ) )
        {
            return savePath;
        }
        return savePath + ".mmldata";
    }

    std::uint32_t CustomSaveDataStore::Crc32( const std::string& bytes )
    {
        std::uint32_t crc = 0xFFFFFFFFu;
        for( std::size_t i = 0; i < bytes.size(); ++i )
        {
            crc ^= static_cast< unsigned char >( bytes[ i ] );
            for( int bit = 0; bit < 8; ++bit )
            {
                const std::uint32_t mask =
                    static_cast< std::uint32_t >( -( static_cast< int >(
                        crc & 1u ) ) );
                crc = ( crc >> 1 ) ^ ( 0xEDB88320u & mask );
            }
        }
        return ~crc;
    }

    bool CustomSaveDataStore::ValidateEntries(
        const std::vector< CustomSaveDataEntry >& entries,
        std::string& error )
    {
        error.clear();
        if( entries.size() > kMaxEntries )
        {
            error = "too many custom save-data entries";
            return false;
        }
        std::map< std::string, bool > seen;
        std::size_t total = 0;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const CustomSaveDataEntry& entry = entries[ i ];
            if( !IsValidEntryName( entry.name ) )
            {
                error = "invalid custom save-data entry name";
                return false;
            }
            if( entry.value.size() > kMaxValueLength )
            {
                error = "custom save-data entry value is too large";
                return false;
            }
            if( seen.find( entry.name ) != seen.end() )
            {
                error = "duplicate custom save-data entry name";
                return false;
            }
            seen[ entry.name ] = true;
            total += 2 + 4 + entry.name.size() + entry.value.size();
            if( kHeaderSize + total + kFooterSize > kMaxFileSize )
            {
                error = "custom save-data sidecar exceeds the maximum file size";
                return false;
            }
        }
        return true;
    }

    bool CustomSaveDataStore::Serialize(
        const std::vector< CustomSaveDataEntry >& entries,
        const SaveIdentity& save,
        std::string& bytes,
        std::string& error )
    {
        bytes.clear();
        std::string fingerprint;
        if( !BuildFingerprint( save, fingerprint, error ) )
        {
            error = "invalid save identity: " + error;
            return false;
        }
        if( !ValidateEntries( entries, error ) )
        {
            return false;
        }

        std::vector< CustomSaveDataEntry > sorted = entries;
        std::sort( sorted.begin(), sorted.end(), EntryLess() );

        std::string payload;
        payload.reserve( entries.size() * 32 );
        for( std::size_t i = 0; i < sorted.size(); ++i )
        {
            const CustomSaveDataEntry& entry = sorted[ i ];
            AppendU16( payload,
                       static_cast< unsigned int >( entry.name.size() ) );
            AppendU32( payload,
                       static_cast< unsigned int >( entry.value.size() ) );
            payload += entry.name;
            payload += entry.value;
        }
        if( kHeaderSize + payload.size() + kFooterSize > kMaxFileSize )
        {
            error = "custom save-data sidecar exceeds the maximum file size";
            return false;
        }

        bytes.reserve( kHeaderSize + payload.size() + kFooterSize );
        bytes += "MMLD";
        AppendU16( bytes, kFormatVersion );
        AppendU16( bytes, 0 ); // flags
        AppendU32( bytes, static_cast< unsigned int >( sorted.size() ) );
        AppendU32( bytes, static_cast< unsigned int >( payload.size() ) );
        bytes += fingerprint;
        bytes += payload;
        AppendU32( bytes, Crc32( bytes ) );
        return true;
    }

    CustomSaveDataDecodeResult CustomSaveDataStore::Deserialize(
        const std::string& bytes )
    {
        CustomSaveDataDecodeResult result;
        if( bytes.empty() )
        {
            result.status = CustomSaveDataDecodeStatus::Empty;
            result.error = "sidecar file is empty";
            return result;
        }
        if( bytes.size() > kMaxFileSize )
        {
            result.status = CustomSaveDataDecodeStatus::TooLarge;
            result.error = "sidecar exceeds the maximum file size";
            return result;
        }
        if( bytes.size() < kHeaderSize + kFooterSize )
        {
            result.status = CustomSaveDataDecodeStatus::TooSmall;
            result.error = "sidecar is too small";
            return result;
        }
        if( bytes.compare( 0, 4, "MMLD" ) != 0 )
        {
            result.status = CustomSaveDataDecodeStatus::BadMagic;
            result.error = "bad sidecar magic";
            return result;
        }
        const unsigned int version = ReadU16( bytes, 4 );
        if( version != kFormatVersion )
        {
            result.status = CustomSaveDataDecodeStatus::UnsupportedVersion;
            result.error = "unsupported custom save-data sidecar version";
            return result;
        }
        const unsigned int flags = ReadU16( bytes, 6 );
        if( flags != 0 )
        {
            result.status = CustomSaveDataDecodeStatus::UnsupportedFlags;
            result.error = "unsupported custom save-data sidecar flags";
            return result;
        }
        const unsigned int recordCount = ReadU32( bytes, 8 );
        const unsigned int payloadLength = ReadU32( bytes, 12 );
        if( recordCount > kMaxEntries )
        {
            result.status = CustomSaveDataDecodeStatus::BadHeader;
            result.error = "too many records in header";
            return result;
        }
        if( static_cast< std::size_t >( payloadLength ) >
            kMaxFileSize - kHeaderSize - kFooterSize )
        {
            result.status = CustomSaveDataDecodeStatus::BadHeader;
            result.error = "payload length exceeds sidecar limits";
            return result;
        }
        const std::size_t expected =
            kHeaderSize + static_cast< std::size_t >( payloadLength ) +
            kFooterSize;
        if( bytes.size() != expected )
        {
            result.status = CustomSaveDataDecodeStatus::SizeMismatch;
            result.error = "sidecar size does not match header";
            return result;
        }
        const std::uint32_t storedCrc = ReadU32( bytes, bytes.size() - 4 );
        const std::uint32_t actualCrc = Crc32( bytes.substr( 0, bytes.size() - 4 ) );
        if( storedCrc != actualCrc )
        {
            result.status = CustomSaveDataDecodeStatus::BadCrc;
            result.error = "sidecar CRC mismatch";
            return result;
        }

        std::size_t offset = kHeaderSize;
        const std::size_t payloadEnd = kHeaderSize + payloadLength;
        std::vector< CustomSaveDataEntry > entries;
        std::map< std::string, bool > seen;
        for( unsigned int i = 0; i < recordCount; ++i )
        {
            if( offset + 6 > payloadEnd )
            {
                result.status = CustomSaveDataDecodeStatus::TruncatedRecord;
                result.error = "truncated record header";
                return result;
            }
            const unsigned int nameLength = ReadU16( bytes, offset );
            offset += 2;
            const unsigned int valueLength = ReadU32( bytes, offset );
            offset += 4;
            if( nameLength == 0 || nameLength > kMaxNameLength ||
                valueLength > kMaxValueLength )
            {
                result.status = CustomSaveDataDecodeStatus::BadRecord;
                result.error = "invalid record lengths";
                return result;
            }
            if( offset + nameLength + valueLength > payloadEnd )
            {
                result.status = CustomSaveDataDecodeStatus::TruncatedRecord;
                result.error = "record extends beyond payload";
                return result;
            }
            const std::string name = bytes.substr( offset, nameLength );
            offset += nameLength;
            const std::string value = bytes.substr( offset, valueLength );
            offset += valueLength;
            if( !IsValidEntryName( name ) )
            {
                result.status = CustomSaveDataDecodeStatus::BadRecord;
                result.error = "invalid record name";
                return result;
            }
            if( seen.find( name ) != seen.end() )
            {
                result.status = CustomSaveDataDecodeStatus::DuplicateRecord;
                result.error = "duplicate record name";
                return result;
            }
            seen[ name ] = true;
            entries.push_back( CustomSaveDataEntry( name, value ) );
        }
        if( offset != payloadEnd )
        {
            result.status = CustomSaveDataDecodeStatus::BadHeader;
            result.error = "payload length does not match records";
            return result;
        }

        result.status = CustomSaveDataDecodeStatus::Ok;
        result.entries.swap( entries );
        return result;
    }

    namespace
    {
        struct Inspection
        {
            Inspection()
                : status( CustomSaveDataLoadStatus::IoError )
            {
            }

            CustomSaveDataLoadStatus status;
            std::vector< CustomSaveDataEntry > entries;
            std::string message;
        };

        Inspection InspectPath( const std::string& path,
                                const SaveIdentity& save )
        {
            Inspection result;
            std::string bytes;
            std::string error;
            if( !RewardSaveRecovery::ReadFile(
                    path, bytes, CustomSaveDataStore::kMaxFileSize, error ) )
            {
                result.status = CustomSaveDataLoadStatus::IoError;
                result.message = error;
                return result;
            }
            const CustomSaveDataDecodeResult decoded =
                CustomSaveDataStore::Deserialize( bytes );
            if( decoded.status == CustomSaveDataDecodeStatus::UnsupportedVersion ||
                decoded.status == CustomSaveDataDecodeStatus::UnsupportedFlags )
            {
                result.status = CustomSaveDataLoadStatus::UnsupportedVersion;
                result.message = decoded.error;
                return result;
            }
            if( !decoded.IsOk() )
            {
                result.status = CustomSaveDataLoadStatus::Corrupt;
                result.message = decoded.error;
                return result;
            }
            if( !CustomSaveDataStore::ValidateEntries( decoded.entries, error ) )
            {
                result.status = CustomSaveDataLoadStatus::InvalidData;
                result.message = error;
                return result;
            }
            std::string expected;
            if( !BuildFingerprint( save, expected, error ) )
            {
                result.status = CustomSaveDataLoadStatus::InvalidSaveIdentity;
                result.message = error;
                return result;
            }
            const std::string stored = bytes.substr( 16, 32 );
            if( stored != expected )
            {
                result.status = CustomSaveDataLoadStatus::SaveMismatch;
                result.message = "sidecar fingerprint does not match this save";
                return result;
            }
            result.status = CustomSaveDataLoadStatus::Loaded;
            result.entries = decoded.entries;
            return result;
        }

        bool IdentityValid( const SaveIdentity& save, std::string& error )
        {
            return RewardSaveValidator::ValidateIdentity( save, error );
        }
    }

    CustomSaveDataLoadResult CustomSaveDataStore::LoadFile(
        const std::string& sidecarPath,
        const SaveIdentity& save )
    {
        CustomSaveDataLoadResult result;
        if( sidecarPath.empty() )
        {
            result.status = CustomSaveDataLoadStatus::IoError;
            result.message = "empty sidecar path";
            return result;
        }
        std::string error;
        if( !IdentityValid( save, error ) )
        {
            result.status = CustomSaveDataLoadStatus::InvalidSaveIdentity;
            result.message = error;
            return result;
        }

        const std::string backup = RewardSaveRecovery::BackupPath( sidecarPath );
        const std::string temporary =
            RewardSaveRecovery::TemporaryPath( sidecarPath );

        if( !RewardSaveRecovery::Exists( sidecarPath ) )
        {
            CustomSaveDataLoadStatus fallback =
                CustomSaveDataLoadStatus::Missing;
            std::string fallbackMessage;
            std::string fallbackPath;
            if( RewardSaveRecovery::Exists( backup ) )
            {
                const Inspection restored = InspectPath( backup, save );
                if( restored.status == CustomSaveDataLoadStatus::Loaded )
                {
                    result.status = CustomSaveDataLoadStatus::RecoveredFromBackup;
                    result.entries = restored.entries;
                    result.message = "main sidecar missing; loaded backup";
                    result.sourcePath = backup;
                    return result;
                }
                fallback = restored.status;
                fallbackMessage = "backup sidecar: " + restored.message;
                fallbackPath = backup;
            }
            if( RewardSaveRecovery::Exists( temporary ) )
            {
                const Inspection recovered = InspectPath( temporary, save );
                if( recovered.status == CustomSaveDataLoadStatus::Loaded )
                {
                    result.status =
                        CustomSaveDataLoadStatus::RecoveredFromTemporary;
                    result.entries = recovered.entries;
                    result.message = "main and backup missing; loaded temporary";
                    result.sourcePath = temporary;
                    return result;
                }
                if( fallback == CustomSaveDataLoadStatus::Missing )
                {
                    fallback = recovered.status;
                    fallbackMessage = "temporary sidecar: " + recovered.message;
                    fallbackPath = temporary;
                }
            }
            if( fallback != CustomSaveDataLoadStatus::Missing )
            {
                result.status = fallback;
                result.message = fallbackMessage + "; no usable sidecar";
                result.sourcePath = fallbackPath;
                return result;
            }
            result.status = CustomSaveDataLoadStatus::Missing;
            result.message = "sidecar not found";
            return result;
        }

        const Inspection main = InspectPath( sidecarPath, save );
        if( main.status == CustomSaveDataLoadStatus::Loaded )
        {
            RewardSaveRecovery::RemoveFile( temporary );
            result.status = CustomSaveDataLoadStatus::Loaded;
            result.entries = main.entries;
            result.sourcePath = sidecarPath;
            return result;
        }
        if( main.status == CustomSaveDataLoadStatus::UnsupportedVersion ||
            main.status == CustomSaveDataLoadStatus::SaveMismatch ||
            main.status == CustomSaveDataLoadStatus::InvalidSaveIdentity ||
            main.status == CustomSaveDataLoadStatus::IoError )
        {
            result.status = main.status;
            result.message = main.message;
            result.sourcePath = sidecarPath;
            return result;
        }

        std::string quarantineError;
        if( RewardSaveRecovery::Quarantine(
                sidecarPath, result.quarantinedPath, quarantineError ) )
        {
            result.message = "main sidecar invalid: " + main.message +
                             "; quarantined as " + result.quarantinedPath;
        }
        else
        {
            result.message = "main sidecar invalid: " + main.message +
                             "; quarantine failed: " + quarantineError;
        }

        if( RewardSaveRecovery::Exists( backup ) )
        {
            const Inspection restored = InspectPath( backup, save );
            if( restored.status == CustomSaveDataLoadStatus::Loaded )
            {
                result.status = CustomSaveDataLoadStatus::RecoveredFromBackup;
                result.entries = restored.entries;
                result.sourcePath = backup;
                result.message += "; loaded backup";
                return result;
            }
            result.message += "; backup rejected: " + restored.message;
        }
        if( RewardSaveRecovery::Exists( temporary ) )
        {
            const Inspection recovered = InspectPath( temporary, save );
            if( recovered.status == CustomSaveDataLoadStatus::Loaded )
            {
                result.status =
                    CustomSaveDataLoadStatus::RecoveredFromTemporary;
                result.entries = recovered.entries;
                result.sourcePath = temporary;
                result.message += "; loaded temporary";
                return result;
            }
            result.message += "; temporary rejected: " + recovered.message;
        }

        result.status = main.status == CustomSaveDataLoadStatus::InvalidData
            ? CustomSaveDataLoadStatus::InvalidData
            : CustomSaveDataLoadStatus::Corrupt;
        result.sourcePath = sidecarPath;
        return result;
    }

    CustomSaveDataWriteResult CustomSaveDataStore::SaveFile(
        const std::string& sidecarPath,
        const std::vector< CustomSaveDataEntry >& entries,
        const SaveIdentity& save )
    {
        CustomSaveDataWriteResult result;
        result.path = sidecarPath;
        if( sidecarPath.empty() )
        {
            result.error = "empty sidecar path";
            return result;
        }

        std::string bytes;
        std::string error;
        if( !Serialize( entries, save, bytes, error ) )
        {
            result.error = "cannot serialize sidecar: " + error;
            return result;
        }

        if( RewardSaveRecovery::Exists( sidecarPath ) )
        {
            const Inspection existing = InspectPath( sidecarPath, save );
            if( existing.status == CustomSaveDataLoadStatus::UnsupportedVersion )
            {
                result.error = "refusing to overwrite a newer sidecar: " +
                               existing.message;
                return result;
            }
            if( existing.status != CustomSaveDataLoadStatus::Loaded &&
                existing.status != CustomSaveDataLoadStatus::SaveMismatch )
            {
                std::string quarantineError;
                if( !RewardSaveRecovery::Quarantine(
                        sidecarPath, result.quarantinedPath, quarantineError ) )
                {
                    result.error = "cannot quarantine the invalid sidecar: " +
                                   quarantineError;
                    return result;
                }
            }
            else if( existing.status == CustomSaveDataLoadStatus::SaveMismatch )
            {
                // The merged sidecar belongs to a new save identity; preserve
                // the previous bound file before replacing it.
                std::string quarantineError;
                if( !RewardSaveRecovery::Quarantine(
                        sidecarPath, result.quarantinedPath, quarantineError ) )
                {
                    result.error = "cannot quarantine the mismatched sidecar: " +
                                   quarantineError;
                    return result;
                }
            }
        }

        RewardSaveRecoveryOptions options;
        options.createBackup = true;
        options.enableDirectorySync = true;
        options.faultInjector = NULL;
        const RewardSaveCommitResult committed = RewardSaveRecovery::Commit(
            sidecarPath, bytes, options, kMaxFileSize );
        result.committed = committed.committed;
        result.backupCreated = committed.backupCreated;
        result.directorySynced = committed.directorySynced;
        result.error = committed.error;
        if( !committed.success )
        {
            return result;
        }

        std::string finalBytes;
        if( !RewardSaveRecovery::ReadFile(
                sidecarPath, finalBytes, kMaxFileSize, error ) ||
            finalBytes != bytes )
        {
            result.error = "post-commit verification failed: " + error;
            return result;
        }
        const CustomSaveDataDecodeResult decoded = Deserialize( finalBytes );
        if( !decoded.IsOk() )
        {
            result.error = "post-commit decode failed: " + decoded.error;
            return result;
        }
        result.success = true;
        return result;
    }
}
