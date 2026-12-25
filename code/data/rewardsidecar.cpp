#include <data/rewardsidecar.h>

#include <data/gamedatamanager.h>
#include <data/savegameinfo.h>
#include <mission/charactersheet/charactersheetmanager.h>
#include <mission/rewards/merchandise.h>
#include <mission/rewards/reward.h>
#include <mission/rewards/rewardsmanager.h>

#include <MobileModLoader.h>
#include <raddebug.hpp>

#include <cstring>
#include <string>
#include <vector>

namespace
{
    struct SlotIdentity
    {
        SlotIdentity() : valid( false ) {}
        bool valid;
        MobileModLoader::RewardSidecarMetadata metadata;
    };

    SlotIdentity sSlotIdentity[ 8 ];

    MobileModLoader::RewardSidecarMetadata ToMetadata(
        const SaveGameInfoData* data )
    {
        MobileModLoader::RewardSidecarMetadata metadata;
        if( data == NULL )
        {
            return metadata;
        }
        metadata.magicNumber = data->m_magicNumber;
        metadata.year = data->m_timeStamp.m_Year;
        metadata.month = data->m_timeStamp.m_Month;
        metadata.day = data->m_timeStamp.m_Day;
        metadata.hour = data->m_timeStamp.m_Hour;
        metadata.minute = data->m_timeStamp.m_Minute;
        metadata.second = data->m_timeStamp.m_Second;
        metadata.level = data->m_level;
        metadata.mission = data->m_mission;
        metadata.fileSize = data->m_fileSize;
        return metadata;
    }

    std::string SaveFileNameForSlot( unsigned int slot )
    {
        char filename[ 32 ];
        GetGameDataManager()->FormatSavedGameFilename( filename,
                                                       sizeof( filename ),
                                                       slot );
        return std::string( filename );
    }

    const char* RewardTypeName( Reward::eRewardType type )
    {
        switch( type )
        {
        case Reward::ALT_SKIN_OTHER:
        case Reward::ALT_SKIN_GOOD:
            return "skin";
        case Reward::ALT_PLAYERCAR:
            return "car";
        case Reward::FE_TOY:
            return "fe_toy";
        default:
            return NULL;
        }
    }

    bool MatchesRewardType( Merchandise* merchandise, const std::string& type )
    {
        if( merchandise == NULL )
        {
            return false;
        }
        if( type == "skin" )
        {
            return merchandise->GetRewardType() == Reward::ALT_SKIN_OTHER ||
                   merchandise->GetRewardType() == Reward::ALT_SKIN_GOOD;
        }
        if( type == "car" )
        {
            return merchandise->GetRewardType() == Reward::ALT_PLAYERCAR;
        }
        if( type == "fe_toy" )
        {
            return merchandise->GetRewardType() == Reward::FE_TOY;
        }
        return false;
    }

    void CollectCurrentPurchases(
        std::vector< MobileModLoader::RewardPurchaseEntry >& entries )
    {
        entries.clear();
        RewardsManager* rewards = RewardsManager::GetInstance();
        if( rewards == NULL )
        {
            return;
        }
        for( int level = 0; level < MAX_LEVELS; ++level )
        {
            TokenStoreInventory* inventory =
                rewards->GetTokenStoreInventoryList( level );
            if( inventory == NULL )
            {
                continue;
            }
            for( std::size_t i = 0; i < inventory->mInventoryList.size(); ++i )
            {
                Merchandise* item = inventory->mInventoryList[ i ];
                if( item == NULL || !item->RewardStatus() )
                {
                    continue;
                }
                const char* type = RewardTypeName( item->GetRewardType() );
                if( type == NULL )
                {
                    continue;
                }
                MobileModLoader::RewardPurchaseEntry entry;
                entry.level = level + 1;
                entry.name = item->GetName();
                entry.type = type;
                entries.push_back( entry );
            }
        }
    }

    void ApplyLoadedPurchases(
        const std::vector< MobileModLoader::RewardPurchaseEntry >& entries )
    {
        RewardsManager* rewards = RewardsManager::GetInstance();
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        if( rewards == NULL || sheet == NULL )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const int level = entries[ i ].level - 1;
            if( level < 0 || level >= MAX_LEVELS )
            {
                continue;
            }
            Merchandise* item = rewards->GetMerchandise(
                level, entries[ i ].name.c_str() );
            if( !MatchesRewardType( item, entries[ i ].type ) )
            {
                continue;
            }
            const int index = rewards->GetMerchandiseIndex(
                level, entries[ i ].name.c_str() );
            if( index >= 0 )
            {
                sheet->MarkPurchasedRewardFromSidecar( level, index );
            }
        }
    }
}

namespace RewardSidecar
{
    void OnLoadComplete( unsigned int slot, const SaveGameInfoData* info )
    {
        if( slot >= 8 || info == NULL )
        {
            return;
        }
        const MobileModLoader::RewardSidecarMetadata metadata =
            ToMetadata( info );
        const std::string saveFileName = SaveFileNameForSlot( slot );
        std::vector< MobileModLoader::RewardPurchaseEntry > loaded;
        std::string message;
        const bool ok = MobileModLoader::LoadRewardSidecar(
            saveFileName, metadata, loaded, message );
        if( ok )
        {
            ApplyLoadedPurchases( loaded );
        }
        rReleasePrintf( "[RewardSidecar] load slot %u (%s): %s\n",
                        slot + 1, saveFileName.c_str(), message.c_str() );
        sSlotIdentity[ slot ].valid = true;
        sSlotIdentity[ slot ].metadata = metadata;
    }

    void OnSaveComplete( unsigned int slot, const SaveGameInfoData* info )
    {
        if( slot >= 8 || info == NULL )
        {
            return;
        }
        const MobileModLoader::RewardSidecarMetadata metadata =
            ToMetadata( info );
        const std::string saveFileName = SaveFileNameForSlot( slot );
        std::vector< MobileModLoader::RewardPurchaseEntry > purchased;
        CollectCurrentPurchases( purchased );
        std::string message;
        const bool ok = MobileModLoader::SaveRewardSidecar(
            saveFileName, metadata,
            sSlotIdentity[ slot ].valid ? &sSlotIdentity[ slot ].metadata : NULL,
            purchased, message );
        if( ok )
        {
            sSlotIdentity[ slot ].valid = true;
            sSlotIdentity[ slot ].metadata = metadata;
        }
        rReleasePrintf( "[RewardSidecar] save slot %u (%s): %s\n",
                        slot + 1, saveFileName.c_str(), message.c_str() );
    }

    void OnDeleteGame( const char* fileName )
    {
        if( fileName == NULL || fileName[ 0 ] == '\0' )
        {
            return;
        }
        const std::string name( fileName );
        if( name.size() >= 5 && name.compare( 0, 4, "Save" ) == 0 )
        {
            const char digit = name[ 4 ];
            if( digit >= '1' && digit <= '8' )
            {
                sSlotIdentity[ digit - '1' ].valid = false;
            }
        }
        MobileModLoader::DeleteRewardSidecar( name );
    }

    void OnResetGame()
    {
        for( unsigned int i = 0; i < 8; ++i )
        {
            sSlotIdentity[ i ].valid = false;
        }
    }
}
