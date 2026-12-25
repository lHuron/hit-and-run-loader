#include "MobileModLoader.h"

#include "rewards/RewardSaveRecovery.h"
#include "rewards/RewardSaveSerializer.h"
#include "rewards/RewardSaveStore.h"
#include "rewards/RewardSaveValidator.h"
#include "rewards/StableRewardId.h"
#include "util/PathUtils.h"
#include "vfs/ModContentRegistry.h"
#include "vfs/VfsSnapshot.h"

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace
    {
        SaveIdentity ToSaveIdentity( const RewardSidecarMetadata& metadata )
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
                if( i + 1 < name.size() && name[ i ] == '.' && name[ i + 1 ] == '.' )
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
            return RewardSaveStore::SidecarPathForSave( base );
        }

        std::string Lower( const std::string& value )
        {
            return PathUtils::ToLowerAscii( value );
        }

        bool FindCurrentStableIdentity(
            const std::vector< RewardStableIdentity >& identities,
            int level, const std::string& name, const std::string& type,
            RewardStableIdentity& out )
        {
            const std::string wantedName = Lower( name );
            const std::string wantedType = Lower( type );
            for( std::size_t i = 0; i < identities.size(); ++i )
            {
                if( identities[ i ].level == level &&
                    Lower( identities[ i ].name ) == wantedName &&
                    Lower( identities[ i ].type ) == wantedType )
                {
                    out = identities[ i ];
                    return true;
                }
            }
            return false;
        }
    }

    RewardSidecarMetadata::RewardSidecarMetadata()
        : magicNumber( 0 ),
          year( 0 ),
          month( 0 ),
          day( 0 ),
          hour( 0 ),
          minute( 0 ),
          second( 0 ),
          level( 0 ),
          mission( 0 ),
          fileSize( 0 )
    {
    }

    RewardPurchaseEntry::RewardPurchaseEntry()
        : level( 0 )
    {
    }

    std::string GetRewardSidecarPath( const std::string& saveFileName )
    {
        return ResolveSidecarPath( saveFileName );
    }

    bool GetRewardStableIdForPurchase( int level, const std::string& name,
                                       const std::string& type,
                                       std::string& stableId,
                                       std::string& canonicalKey )
    {
        stableId.clear();
        canonicalKey.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }
        RewardStableIdentity identity;
        if( !FindCurrentStableIdentity( snapshot->GetRewardIdentities(),
                                        level, name, type, identity ) )
        {
            return false;
        }
        stableId = identity.stableId;
        canonicalKey = identity.canonicalKey;
        return true;
    }

    bool SaveRewardSidecar( const std::string& saveFileName,
                            const RewardSidecarMetadata& identity,
                            const RewardSidecarMetadata* previousIdentity,
                            const std::vector< RewardPurchaseEntry >& purchased,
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
        RewardSaveStoreOptions options;
        options.allowReplaceMismatchedSidecar = true;
        RewardSaveStore store( path, options );

        RewardSaveData data;
        bool hasExisting = false;
        if( previousIdentity != NULL )
        {
            RewardSaveLoadResult prior =
                store.Load( ToSaveIdentity( *previousIdentity ) );
            if( prior.HasUsableData() )
            {
                data = prior.data;
                hasExisting = true;
            }
        }
        if( !hasExisting )
        {
            // A previous-identity pointer may be absent for a first save in
            // this session; accept an existing sidecar already bound to the
            // exact same identity (for example the same-second re-save).
            RewardSaveLoadResult same = store.Load( saveIdentity );
            if( same.HasUsableData() )
            {
                data = same.data;
            }
        }

        struct RecordOwner
        {
            StableRewardId id;
            RewardPurchaseState state;
        };
        std::map< std::string, RecordOwner > records;
        for( std::size_t i = 0; i < data.records.size(); ++i )
        {
            RecordOwner owner;
            owner.id = data.records[ i ].id;
            owner.state = data.records[ i ].state;
            records[ owner.id.GetValue() ] = owner;
        }

        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( snapshot )
        {
            for( std::size_t i = 0; i < purchased.size(); ++i )
            {
                const RewardPurchaseEntry& purchase = purchased[ i ];
                RewardStableIdentity current;
                if( !FindCurrentStableIdentity( snapshot->GetRewardIdentities(),
                                                purchase.level, purchase.name,
                                                purchase.type, current ) )
                {
                    continue;
                }
                StableRewardId restored;
                if( !StableRewardIdFactory::Restore(
                        current.stableId, current.canonicalKey, restored ) )
                {
                    continue;
                }
                RecordOwner owner;
                owner.id = restored;
                owner.state = RewardPurchaseState::Purchased;
                records[ owner.id.GetValue() ] = owner;
            }
        }

        if( records.empty() )
        {
            // No stable rewards remain (for example only original rewards are
            // owned). Remove a stale sidecar of this slot instead of binding
            // an empty extension to the new save.
            DeleteRewardSidecar( saveFileName );
            message = "no stable rewards; sidecar cleared";
            return true;
        }

        const std::vector< std::string > opaqueDictionary =
            data.opaqueDictionaryRecords;
        const std::vector< std::string > opaqueEntries =
            data.opaqueEntryRecords;
        data.Clear();
        data.strongSaveBinding = false;
        data.opaqueDictionaryRecords = opaqueDictionary;
        data.opaqueEntryRecords = opaqueEntries;
        for( std::map< std::string, RecordOwner >::const_iterator it =
                 records.begin(); it != records.end(); ++it )
        {
            data.records.push_back(
                RewardSaveRecord( it->second.id, it->second.state ) );
        }

        const RewardSaveWriteResult result = store.Save( data, saveIdentity );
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

    bool LoadRewardSidecar( const std::string& saveFileName,
                            const RewardSidecarMetadata& identity,
                            std::vector< RewardPurchaseEntry >& purchased,
                            std::string& message )
    {
        purchased.clear();
        message.clear();
        const std::string path = ResolveSidecarPath( saveFileName );
        if( path.empty() )
        {
            message = "sidecar path unavailable";
            return false;
        }
        RewardSaveStore store( path );
        const RewardSaveLoadResult result =
            store.Load( ToSaveIdentity( identity ) );
        if( !result.HasUsableData() )
        {
            message = "sidecar not applied: " + result.message;
            return false;
        }

        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            message = "no published mod snapshot";
            return false;
        }
        const std::vector< RewardStableIdentity >& identities =
            snapshot->GetRewardIdentities();
        std::size_t applied = 0;
        for( std::size_t i = 0; i < result.data.records.size(); ++i )
        {
            const RewardSaveRecord& record = result.data.records[ i ];
            if( record.state != RewardPurchaseState::Purchased &&
                record.state != RewardPurchaseState::Unlocked )
            {
                continue;
            }
            // The canonical key is normalized to lowercase, but the game's
            // reward lookup is case-sensitive. Return the exact name/type of
            // the currently published identity instead of the key text.
            const RewardStableIdentity* current = NULL;
            for( std::size_t j = 0; j < identities.size(); ++j )
            {
                if( identities[ j ].stableId == record.id.GetValue() &&
                    identities[ j ].canonicalKey ==
                        record.id.GetCanonicalKey() )
                {
                    current = &identities[ j ];
                    break;
                }
            }
            if( current == NULL )
            {
                continue; // mod disabled or reward removed: keep in file
            }
            RewardPurchaseEntry entry;
            entry.level = current->level;
            entry.name = current->name;
            entry.type = current->type;
            purchased.push_back( entry );
            ++applied;
        }
        message = "sidecar loaded from " + result.sourcePath +
                  " (" + std::to_string( applied ) + " current record(s))";
        return true;
    }

    bool DeleteRewardSidecar( const std::string& saveFileName )
    {
        const std::string path = ResolveSidecarPath( saveFileName );
        if( path.empty() )
        {
            return false;
        }
        bool ok = true;
        if( RewardSaveRecovery::Exists( path ) &&
            !RewardSaveRecovery::RemoveFile( path ) )
        {
            ok = false;
        }
        if( RewardSaveRecovery::Exists( RewardSaveRecovery::BackupPath( path ) ) &&
            !RewardSaveRecovery::RemoveFile(
                RewardSaveRecovery::BackupPath( path ) ) )
        {
            ok = false;
        }
        if( RewardSaveRecovery::Exists( RewardSaveRecovery::TemporaryPath( path ) ) &&
            !RewardSaveRecovery::RemoveFile(
                RewardSaveRecovery::TemporaryPath( path ) ) )
        {
            ok = false;
        }
        return ok;
    }
}
