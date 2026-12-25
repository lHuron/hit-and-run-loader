#include "MobileModLoader.h"

#include "saves/CustomSaveDataStore.h"
#include "rewards/RewardSaveRecovery.h"
#include "util/PathUtils.h"

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace
    {
        SaveIdentity ToSaveIdentity( const CustomSaveDataMetadata& metadata )
        {
            SaveIdentity identity;
            identity.magicNumber = metadata.magicNumber;
            identity.year = metadata.year;
            identity.month = metadata.month;
            identity.day = metadata.day;
            identity.hour = metadata.hour;
            identity.minute = metadata.minute;
            identity.second = metadata.second;
            identity.level = metadata.level;
            identity.mission = metadata.mission;
            identity.fileSize = metadata.fileSize;
            identity.hasContentDigest = false;
            return identity;
        }

        bool IsSafeSaveName( const std::string& name )
        {
            if( name.empty() || name == "." || name == ".." )
            {
                return false;
            }
            for( std::size_t i = 0; i < name.size(); ++i )
            {
                const char c = name[ i ];
                if( c == '/' || c == '\\' || c == ':' || c < 0x20 )
                {
                    return false;
                }
                if( i + 1 < name.size() && name[ i ] == '.' &&
                    name[ i + 1 ] == '.' )
                {
                    return false;
                }
            }
            return true;
        }

        std::string ResolveSidecarPath( const std::string& saveFileName )
        {
            if( !IsSafeSaveName( saveFileName ) )
            {
                return std::string();
            }
            const char* root = std::getenv( "SHAR_GAME_ROOT" );
            std::string base = saveFileName;
            if( root != NULL && root[ 0 ] != '\0' )
            {
                base = PathUtils::Join( std::string( root ), saveFileName );
            }
            return CustomSaveDataStore::SidecarPathForSave( base );
        }
    }

    std::string GetCustomSaveDataPath( const std::string& saveFileName )
    {
        return ResolveSidecarPath( saveFileName );
    }

    bool SaveCustomSaveData( const std::string& saveFileName,
                             const CustomSaveDataMetadata& identity,
                             const CustomSaveDataMetadata* previousIdentity,
                             const std::vector< CustomSaveDataEntry >& entries,
                             std::string& message )
    {
        message.clear();
        const std::string path = ResolveSidecarPath( saveFileName );
        if( path.empty() )
        {
            message = "sidecar path unavailable";
            return false;
        }
        const SaveIdentity saveIdentity = ToSaveIdentity( identity );

        std::string error;
        if( !RewardSaveValidator::ValidateIdentity( saveIdentity, error ) )
        {
            message = "invalid save identity: " + error;
            return false;
        }

        std::map< std::string, std::string > merged;
        auto mergeExisting = [ & ]( const CustomSaveDataMetadata& prior ) {
            const CustomSaveDataLoadResult loaded =
                CustomSaveDataStore::LoadFile( path,
                                               ToSaveIdentity( prior ) );
            if( loaded.HasUsableData() )
            {
                for( std::size_t i = 0; i < loaded.entries.size(); ++i )
                {
                    merged[ loaded.entries[ i ].name ] =
                        loaded.entries[ i ].value;
                }
            }
        };
        if( previousIdentity != NULL )
        {
            mergeExisting( *previousIdentity );
        }
        if( merged.empty() )
        {
            mergeExisting( identity );
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].name.empty() )
            {
                continue;
            }
            merged[ entries[ i ].name ] = entries[ i ].value;
        }

        if( merged.empty() )
        {
            DeleteCustomSaveData( saveFileName );
            message = "no custom data; sidecar cleared";
            return true;
        }

        std::vector< CustomSaveDataEntry > records;
        records.reserve( merged.size() );
        for( std::map< std::string, std::string >::const_iterator it =
                 merged.begin(); it != merged.end(); ++it )
        {
            records.push_back(
                CustomSaveDataEntry( it->first, it->second ) );
        }

        const CustomSaveDataWriteResult result =
            CustomSaveDataStore::SaveFile( path, records, saveIdentity );
        if( !result.success )
        {
            message = "sidecar save failed: " + result.error;
            return false;
        }
        message = result.backupCreated
            ? "sidecar saved (with backup)"
            : "sidecar saved";
        return true;
    }

    bool LoadCustomSaveData( const std::string& saveFileName,
                             const CustomSaveDataMetadata& identity,
                             std::vector< CustomSaveDataEntry >& entries,
                             std::string& message )
    {
        entries.clear();
        message.clear();
        const std::string path = ResolveSidecarPath( saveFileName );
        if( path.empty() )
        {
            message = "sidecar path unavailable";
            return false;
        }
        const CustomSaveDataLoadResult result =
            CustomSaveDataStore::LoadFile( path, ToSaveIdentity( identity ) );
        if( !result.HasUsableData() )
        {
            message = "sidecar not applied: " + result.message;
            return false;
        }
        entries = result.entries;
        message = "sidecar loaded from " + result.sourcePath +
                  " (" + std::to_string( entries.size() ) + " record(s))";
        return true;
    }

    bool DeleteCustomSaveData( const std::string& saveFileName )
    {
        const std::string path = ResolveSidecarPath( saveFileName );
        if( path.empty() )
        {
            return false;
        }
        bool ok = true;
        const std::string backup = RewardSaveRecovery::BackupPath( path );
        const std::string temporary =
            RewardSaveRecovery::TemporaryPath( path );
        if( RewardSaveRecovery::Exists( path ) &&
            !RewardSaveRecovery::RemoveFile( path ) )
        {
            ok = false;
        }
        if( RewardSaveRecovery::Exists( backup ) &&
            !RewardSaveRecovery::RemoveFile( backup ) )
        {
            ok = false;
        }
        if( RewardSaveRecovery::Exists( temporary ) &&
            !RewardSaveRecovery::RemoveFile( temporary ) )
        {
            ok = false;
        }
        return ok;
    }
}
