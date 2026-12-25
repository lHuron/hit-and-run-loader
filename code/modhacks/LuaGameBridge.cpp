#include <modhacks/LuaGameBridge.h>

#include <MobileModLoader.h>
#include <data/customsavedata.h>
#include <mission/charactersheet/charactersheet.h>
#include <mission/charactersheet/charactersheetmanager.h>
#include <mission/gameplaymanager.h>
#include <mission/rewards/reward.h>
#include <mission/rewards/rewardsmanager.h>
#include <render/Enums/RenderEnums.h>
#include <worldsim/character/character.h>
#include <worldsim/character/charactermanager.h>
#include <worldsim/coins/coinmanager.h>
#include <worldsim/redbrick/vehicle.h>

#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace
{
    bool ValidLevelIndex( int level )
    {
        return level >= 1 && level <= static_cast< int >( RenderEnums::numLevels );
    }

    bool ValidCardSheetLevel( int level )
    {
        return level >= 1 && level < 8;
    }

    std::string GetCurrentCarName()
    {
        GameplayManager* manager = GetGameplayManager();
        if( manager != NULL )
        {
            Vehicle* vehicle = manager->GetCurrentVehicle();
            if( vehicle != NULL && vehicle->GetName() != NULL &&
                vehicle->GetName()[ 0 ] != '\0' )
            {
                return std::string( vehicle->GetName() );
            }
            const int levelIndex =
                static_cast< int >( manager->GetCurrentLevelIndex() );
            RewardsManager* rewards = GetRewardsManager();
            if( rewards != NULL && rewards->ScriptLoaded() )
            {
                Reward* reward = rewards->GetReward(
                    levelIndex, Reward::eDefaultCar);
                if( reward != NULL && reward->GetName() != NULL &&
                    reward->GetName()[ 0 ] != '\0' &&
                    std::strcmp( reward->GetName(), "NULL" ) != 0 )
                {
                    return std::string( reward->GetName() );
                }
            }
        }
        return std::string();
    }

    int GetCurrentLevelNumber()
    {
        GameplayManager* manager = GetGameplayManager();
        return manager != NULL
            ? static_cast< int >( manager->GetCurrentLevelIndex() ) + 1 : 0;
    }

    int GetCurrentMissionNumber()
    {
        GameplayManager* manager = GetGameplayManager();
        return manager != NULL ? manager->GetCurrentMissionIndex() : 0;
    }

    std::string GetCurrentSkinName()
    {
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        GameplayManager* manager = GetGameplayManager();
        const int levelIndex = manager != NULL
            ? static_cast< int >( manager->GetCurrentLevelIndex() ) : 0;
        if( sheet != NULL && levelIndex >= 0 && levelIndex < 8 )
        {
            const char* skin = sheet->QueryCurrentSkin(
                static_cast< RenderEnums::LevelEnum >( levelIndex ) );
            if( skin != NULL && skin[ 0 ] != '\0' &&
                std::strcmp( skin, "NULL" ) != 0 )
            {
                return std::string( skin );
            }
        }
        CharacterManager* characters = GetCharacterManager();
        if( characters != NULL )
        {
            Character* character = characters->GetCharacter( 0 );
            if( character != NULL )
            {
                const char* model = characters->GetModelName( character );
                if( model != NULL && model[ 0 ] != '\0' )
                {
                    return std::string( model );
                }
            }
        }
        return std::string();
    }

    int GetCoinsValue()
    {
        CoinManager* coins = GetCoinManager();
        return coins != NULL ? coins->GetBankValue() : 0;
    }

    int GetHighestMission()
    {
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        if( sheet == NULL )
        {
            return 0;
        }
        return static_cast< int >( sheet->QueryHighestMission().mMissionNumber );
    }

    int GetSkinsPurchased( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return 0;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL ? sheet->QueryNumSkinsUnlocked(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) ) : 0;
    }

    int GetCarsPurchased( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return 0;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL ? sheet->QueryNumCarUnlocked(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) ) : 0;
    }

    int GetGagsCompleted( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return 0;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL ? sheet->QueryNumGagsViewed(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) ) : 0;
    }

    int GetWaspsDestroyed( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return 0;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL ? sheet->QueryNumWaspsDestroyed(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) ) : 0;
    }

    bool IsMissionCompleted( int level, int mission )
    {
        if( !ValidCardSheetLevel( level ) || mission < 0 || mission >= 10 )
        {
            return false;
        }
        // Launcher numbering: level 1 accepts 0..8; other levels accept
        // 1..8 (mapped to their 0-based slots).
        const int slot = level == 1 ? mission : mission - 1;
        if( slot < 0 || slot >= 10 )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        if( sheet == NULL )
        {
            return false;
        }
        MissionRecord* record = sheet->QueryMissionStatus(
            static_cast< RenderEnums::LevelEnum >( level - 1 ), slot );
        return record != NULL && record->mCompleted != 0;
    }

    bool IsFMVUnlocked( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL && sheet->QueryFMVUnlocked(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) );
    }

    bool IsBonusMissionCompleted( int level )
    {
        if( !ValidCardSheetLevel( level ) )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL && sheet->QueryBonusMissionCompleted(
            static_cast< RenderEnums::LevelEnum >( level - 1 ) );
    }

    bool IsStreetRaceCompleted( int level, int race )
    {
        if( !ValidCardSheetLevel( level ) || race < 1 || race > 3 )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        if( sheet == NULL )
        {
            return false;
        }
        MissionRecord* record = sheet->QueryStreetRaceStatus(
            static_cast< RenderEnums::LevelEnum >( level - 1 ), race - 1 );
        return record != NULL && record->mCompleted != 0;
    }

    bool IsGagCompleted( int level, int gag )
    {
        if( !ValidCardSheetLevel( level ) || gag < 1 || gag > 32 )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL && sheet->QueryGagViewed(
            static_cast< RenderEnums::LevelEnum >( level - 1 ),
            static_cast< unsigned >( gag - 1 ) );
    }

    bool IsWagerRaceCompleted( int level, int race )
    {
        (void)race;
        if( !ValidCardSheetLevel( level ) )
        {
            return false;
        }
        // The character sheet has a single wager/gamble race record per
        // level; it is stored alongside the other mission records.
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        if( sheet == NULL )
        {
            return false;
        }
        MissionRecord* record = sheet->QueryMissionStatus(
            static_cast< RenderEnums::LevelEnum >( level - 1 ),
            RenderEnums::M1 );
        (void)record;
        return false;
    }

    int GetLevelCount()
    {
        return static_cast< int >( RenderEnums::numLevels );
    }

    bool IsCardCollected( int level, int card )
    {
        if( !ValidCardSheetLevel( level ) || card < 1 || card > 7 )
        {
            return false;
        }
        CharacterSheetManager* sheet = GetCharacterSheetManager();
        return sheet != NULL && sheet->QueryCardCollected(
            static_cast< RenderEnums::LevelEnum >( level - 1 ), card - 1 );
    }

    bool IsPersistentObjectDestroyed( const char* objectName )
    {
        (void)objectName;
        return false;
    }

    bool IsRewardUnlocked( int level, const char* rewardName )
    {
        (void)level;
        (void)rewardName;
        return false;
    }

    bool IsCheatEnabled( const char* cheatName )
    {
        (void)cheatName;
        return false;
    }

    bool GetCustomSaveDataValue( const char* name, std::string& value )
    {
        return CustomSaveData::GetValue( name, value );
    }

    void SetCustomSaveDataValue( const char* name, const std::string& value )
    {
        CustomSaveData::SetValue( name, value );
    }

    void GetCustomSaveDataValues(
        std::vector< std::pair< std::string, std::string > >& values )
    {
        CustomSaveData::GetValues( values );
    }

    void GetModsWithCustomSaveData( std::vector< std::string >& names )
    {
        names.clear();
    }
}

void LuaGameBridge::Install()
{
    MobileModLoader::LuaGameHooks hooks;
    hooks.getCurrentCar = &GetCurrentCarName;
    hooks.getCurrentLevel = &GetCurrentLevelNumber;
    hooks.getCurrentMission = &GetCurrentMissionNumber;
    hooks.getCurrentSkin = &GetCurrentSkinName;
    hooks.getCoins = &GetCoinsValue;
    hooks.getHighestLevelMission = &GetHighestMission;
    hooks.getLevelNumSkinsPurchased = &GetSkinsPurchased;
    hooks.getLevelNumCarsPurchased = &GetCarsPurchased;
    hooks.getLevelNumGagsCompleted = &GetGagsCompleted;
    hooks.getLevelNumWaspsDestroyed = &GetWaspsDestroyed;
    hooks.isLevelMissionCompleted = &IsMissionCompleted;
    hooks.isLevelFMVUnlocked = &IsFMVUnlocked;
    hooks.isLevelBonusMissionCompleted = &IsBonusMissionCompleted;
    hooks.isLevelStreetRaceCompleted = &IsStreetRaceCompleted;
    hooks.isLevelGagCompleted = &IsGagCompleted;
    hooks.isLevelWagerRaceCompleted = &IsWagerRaceCompleted;
    hooks.getLevelCount = &GetLevelCount;
    hooks.isLevelCardCollected = &IsCardCollected;
    hooks.isPersistentObjectDestroyed = &IsPersistentObjectDestroyed;
    hooks.isRewardUnlocked = &IsRewardUnlocked;
    hooks.isCheatEnabled = &IsCheatEnabled;
    hooks.getCustomSaveDataValue = &GetCustomSaveDataValue;
    hooks.setCustomSaveDataValue = &SetCustomSaveDataValue;
    hooks.getCustomSaveDataValues = &GetCustomSaveDataValues;
    hooks.getModsWithCustomSaveData = &GetModsWithCustomSaveData;
    MobileModLoader::SetLuaGameHooks( &hooks );
}
