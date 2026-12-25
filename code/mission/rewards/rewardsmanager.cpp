//=============================================================================
// Copyright (C) 2002 Radical Entertainment Ltd.  All rights reserved.
//
// File:        Rewardsmanager.cpp
//
// Description: Implementation for the RewardsManager class.
//
// History:     + Created -- Chuck Chow
//
//=============================================================================

//========================================
// System Includes
//========================================
#include <raddebug.hpp>

//========================================
// Project Includes
//========================================
#include <mission/rewards/reward.h>
#include <mission/rewards/merchandise.h>
#include <mission/rewards/rewardlimits.h>
#include <mission/rewards/rewardsmanager.h>
#include <modhacks/ModHackManager.h>
#include <modhacks/hacks/CustomRewardQuestSupportHack.h>
#include <memory/srrmemory.h>
#include <mission/charactersheet/charactersheet.h>
#include <mission/charactersheet/charactersheetmanager.h>
#include <mission/missionscriptloader.h>

#include <string.h>

//******************************************************************************
//
// Global Data, Local Data, Local Classes
//
//******************************************************************************

#ifdef RAD_E3
const char* REWARDS_SCRIPT_FILE = "scripts\\missions\\e3rwrds.mfk";
#else
const char* REWARDS_SCRIPT_FILE = "scripts\\missions\\rewards.mfk";
#endif

// Static pointer to instance of singleton.

RewardsManager* RewardsManager::spInstance = NULL;


//******************************************************************************
//
// Public Member Functions
//
//******************************************************************************

//==============================================================================
// RewardsManager::CreateInstance
//==============================================================================
//
// Description: Creates the RewardsManager.
//
// Parameters:	None.
//
// Return:      Pointer to the RewardsManager.
//
// Constraints: This is a singleton so only one instance is allowed.
//
//==============================================================================
RewardsManager* RewardsManager::CreateInstance()
{
    rAssert( spInstance == NULL );
MEMTRACK_PUSH_GROUP("RewardsManager");

    spInstance = new (GMA_PERSISTENT) RewardsManager;
    rAssert( spInstance );
    
MEMTRACK_POP_GROUP("RewardsManager");
    return spInstance;
}

//==============================================================================
// RewardsManager::GetInstance
//==============================================================================
//
// Description: - Access point for the RewardsManager singleton.  
//
// Parameters:	None.
//
// Return:      Pointer to the RewardsManager.
//
// Constraints: This is a singleton so only one instance is allowed.
//
//==============================================================================
RewardsManager* RewardsManager::GetInstance()
{
    rAssert( spInstance != NULL );
    
    return spInstance;
}


//==============================================================================
// RewardsManager::DestroyInstance
//==============================================================================
//
// Description: Destroy the RewardsManager.
//
// Parameters:	None.
//
// Return:      None.
//
//==============================================================================
void RewardsManager::DestroyInstance()
{
    rAssert( spInstance != NULL );

    delete (GMA_PERSISTENT,spInstance);
    spInstance = NULL;
}


void RewardsManager::InitRewards()
{
    HeapMgr()->PushHeap( GMA_PERSISTENT );

    for (int i =0; i< MAX_LEVELS +1;i++)
    {
        mRewardsList[i].mStreetRace = new Reward;
        mRewardsList[i].mBonusMission = new Reward;
        mRewardsList[i].mCards = new Reward;
        mRewardsList[i].mDefaultCar = new Reward;
        mRewardsList[i].mDefaultSkin = new Reward;
        mRewardsList[i].mGoldCards = new Reward;
        mRewardsList[i].mWasps = new Reward;
        mRewardsList[i].mBusted = new Reward;
        mRewardsList[i].mDoorbell = new Reward;
        mRewardsList[i].mEvaded = new Reward;
        mRewardsList[i].mGetIn = new Reward;
        mRewardsList[i].mHitAndRun = new Reward;
        mRewardsList[i].mMaxCoins = new Reward;
        mRewardsList[i].mBustedRequiredCount = 1;
        mRewardsList[i].mMaxCoinsRequiredCount = 0;

        mRewardsList[i].mMaxTokensInLevel = 200;
        mRewardsList[i].mTotalGagsInLevel = 10;
        mRewardsList[i].mTotalWaspsInLevel = 20;
        mRewardsList[i].mTotalSkinsInLevel = 0;
        mRewardsList[i].mTotalCarsInLevel = 0;
    }

    HeapMgr()->PopHeap( GMA_PERSISTENT );
}


void RewardsManager::ClearRewards()
{
    //re-lock rewards
    for (int i =0; i< MAX_LEVELS +1;i++)
    {
        mRewardsList[i].mStreetRace->LockReward();
        mRewardsList[i].mBonusMission->LockReward();
        mRewardsList[i].mCards->LockReward();       
        mRewardsList[i].mDefaultCar->LockReward();
        mRewardsList[i].mDefaultSkin->LockReward();
        mRewardsList[i].mGoldCards->LockReward();
        mRewardsList[i].mWasps->LockReward();
        mRewardsList[i].mBusted->LockReward();
        mRewardsList[i].mDoorbell->LockReward();
        mRewardsList[i].mEvaded->LockReward();
        mRewardsList[i].mGetIn->LockReward();
        mRewardsList[i].mHitAndRun->LockReward();
        mRewardsList[i].mMaxCoins->LockReward();
    }

    //relock items from the tokenstore
    for(int j=0; j<MAX_LEVELS;j++)
    {
        TokenStoreInventory& inventory = mLevelTokenStoreList[j];
        for( std::size_t k = 0; k < inventory.mInventoryList.size(); ++k )
        {
            if( inventory.mInventoryList[ k ] != NULL )
            {
                inventory.mInventoryList[ k ]->LockReward();
            }
        }
    }


}

void RewardsManager::OnProcessRequestsComplete( void* pUserData )
{
    mScriptLoaded = true;
}


void RewardsManager::LoadScript()
{
    mScriptLoaded = false;
    for( int i = 0; i <= MAX_LEVELS; ++i )
    {
        mRewardsList[i].mTotalSkinsInLevel = 0;
        mRewardsList[i].mTotalCarsInLevel = 0;
    }
    GetMissionScriptLoader()->LoadScriptAsync( const_cast<char*>( REWARDS_SCRIPT_FILE ), this );
}


int RewardsManager::BindReward(char* name,char* filename, Reward::eRewardType rtype, Reward::eQuestType qtype, int level, int requiredCount)
{
    NameCheck(name);
    FileNameCheck(filename);
    LevelCheck(level);

    if( level >= 0 && level < MAX_LEVELS )
    {
        if( rtype == Reward::ALT_SKIN_OTHER )
        {
            mRewardsList[level].mTotalSkinsInLevel++;
        }
        else if( rtype == Reward::ALT_PLAYERCAR )
        {
            mRewardsList[level].mTotalCarsInLevel++;
        }
    }

    switch (qtype)
    {
    case Reward::eStreetRace:
        {
            mRewardsList[level].mStreetRace->SetName(name);
            mRewardsList[level].mStreetRace->SetLevel(level);
            mRewardsList[level].mStreetRace->SetFilename(filename);
            mRewardsList[level].mStreetRace->SetRewardType(rtype);
            mRewardsList[level].mStreetRace->SetQuestType(qtype);

            break;
        }
    case Reward::eBonusMission:
        {
            mRewardsList[level].mBonusMission->SetName(name);
            mRewardsList[level].mBonusMission->SetLevel(level);
            mRewardsList[level].mBonusMission->SetFilename(filename);
            mRewardsList[level].mBonusMission->SetRewardType(rtype);
            mRewardsList[level].mBonusMission->SetQuestType(qtype);

            break;
        }
    case Reward::eCards:
        {
            mRewardsList[level].mCards->SetName(name);
            mRewardsList[level].mCards->SetLevel(level);
            mRewardsList[level].mCards->SetFilename(filename);
            mRewardsList[level].mCards->SetRewardType(rtype);
            mRewardsList[level].mCards->SetQuestType(qtype);

            break;
        }
    case Reward::eDefaultCar:
        {
            mRewardsList[level].mDefaultCar->SetName(name);
            mRewardsList[level].mDefaultCar->SetLevel(level);
            mRewardsList[level].mStreetRace->SetLevel(level);
            mRewardsList[level].mDefaultCar->SetFilename(filename);
            mRewardsList[level].mDefaultCar->SetRewardType(rtype);
            mRewardsList[level].mDefaultCar->SetQuestType(qtype);

            break;
        }
    case Reward::eDefaultSkin:
        {
            mRewardsList[level].mDefaultSkin->SetName(name);
            mRewardsList[level].mDefaultSkin->SetLevel(level);
            mRewardsList[level].mDefaultSkin->SetFilename(filename);
            mRewardsList[level].mDefaultSkin->SetRewardType(rtype);
            mRewardsList[level].mDefaultSkin->SetQuestType(qtype);

            break;
        }
   case Reward::eGoldCards:
        {
            mRewardsList[level].mCards->SetName(name);
            mRewardsList[level].mCards->SetLevel(level);
            mRewardsList[level].mCards->SetFilename(filename);
            mRewardsList[level].mCards->SetRewardType(rtype);
            mRewardsList[level].mCards->SetQuestType(qtype);

            break;
        }
    case Reward::eWasps:
        {
            Reward* reward = mRewardsList[level].mWasps;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            break;
        }
    case Reward::eBusted:
        {
            Reward* reward = mRewardsList[level].mBusted;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            mRewardsList[level].mBustedRequiredCount =
                requiredCount > 0 ? requiredCount : 1;
            break;
        }
    case Reward::eDoorbell:
        {
            Reward* reward = mRewardsList[level].mDoorbell;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            break;
        }
    case Reward::eEvaded:
        {
            Reward* reward = mRewardsList[level].mEvaded;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            break;
        }
    case Reward::eGetIn:
        {
            Reward* reward = mRewardsList[level].mGetIn;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            break;
        }
    case Reward::eHitAndRun:
        {
            Reward* reward = mRewardsList[level].mHitAndRun;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            break;
        }
    case Reward::eMaxCoins:
        {
            Reward* reward = mRewardsList[level].mMaxCoins;
            reward->SetName(name);
            reward->SetLevel(level);
            reward->SetFilename(filename);
            reward->SetRewardType(rtype);
            reward->SetQuestType(qtype);
            mRewardsList[level].mMaxCoinsRequiredCount = requiredCount;
            break;
        }
    default:
        {
            printf("Unknown eQuestType!\n");
            break;
        }

    }            

    return 0;
}


Reward* RewardsManager::GetReward(int level, Reward::eQuestType qtype)
{
    rAssert( mScriptLoaded );

    // MikeR - adding a check for bad input level and returning NULL if
    // it fails
    if ( LevelCheck(level) == false )
    {
        rTunePrintf( "RewardsManager - GetReward() INVALID LEVEL INDEX!!\n" );
        return NULL;
    }
    switch (qtype)
    {
    case Reward::eBonusMission:
        {
            return mRewardsList[level].mBonusMission;
            break;
        }
    case Reward::eStreetRace:
        {
            return mRewardsList[level].mStreetRace;
            break;
        }
    case Reward::eCards:
        {
            return mRewardsList[level].mCards;
            break;
        }
    
    case Reward::eDefaultCar:
        {
            return mRewardsList[level].mDefaultCar;
            break;
        }
    case Reward::eDefaultSkin:
        {
            return mRewardsList[level].mDefaultSkin;
            break;
        }
    case Reward::eGoldCards:
        {
            return mRewardsList[level].mGoldCards;
            break;
        }
    case Reward::eWasps:
        return mRewardsList[level].mWasps;
    case Reward::eBusted:
        return mRewardsList[level].mBusted;
    case Reward::eDoorbell:
        return mRewardsList[level].mDoorbell;
    case Reward::eEvaded:
        return mRewardsList[level].mEvaded;
    case Reward::eGetIn:
        return mRewardsList[level].mGetIn;
    case Reward::eHitAndRun:
        return mRewardsList[level].mHitAndRun;
    case Reward::eMaxCoins:
        return mRewardsList[level].mMaxCoins;
    default:
        {
            //you shouldnt get this unless you input an invalid quest type
            rAssert(0);
            return NULL;
        }
    }

    return NULL;
     
}//end of GetReward


Reward* RewardsManager::GetReward( int level, tUID id )
{
    // search through all quest types for given level to find reward w/
    // specified UID
    //
    for( int questType = (Reward::eBlank + 1); questType < Reward::NUM_QUESTS; questType++ )
    {
        Reward* pReward = this->GetReward( level, static_cast<Reward::eQuestType>( questType ) );
        if( pReward != NULL && pReward->GetUID() == id )
        {
            // found it!
            //
            return pReward;
        }
    }

    return NULL;
}

int RewardsManager::SetCarAttributes(char* carname,float speed,float acceleration,float toughness,float stability)
{
    //check if the array is full
    if (mCarAttributeRecordIndex >= MAX_CAR_ATTRIBUTE_RECORDS)
    {
        rTuneAssertMsg(0,"Cant Set any more Car Attributes the Records Array  is FULL!!!\n");
        return -1;
    }
    else
    {
        strncpy(mCarAttributeList[mCarAttributeRecordIndex].mName,carname,16);
        mCarAttributeList[mCarAttributeRecordIndex].mName[15]= '\0';
        mCarAttributeList[mCarAttributeRecordIndex].mSpeed = speed;
        mCarAttributeList[mCarAttributeRecordIndex].mAcceleration = acceleration;
        mCarAttributeList[mCarAttributeRecordIndex].mToughness =  toughness;
        mCarAttributeList[mCarAttributeRecordIndex].mStability = stability;
        mCarAttributeRecordIndex++;
        return 0;
    }
}

void RewardsManager::InitCarAttributeRecords( )
{
    for (int i=0;i<MAX_CAR_ATTRIBUTE_RECORDS;i++)
    {
        strcpy(mCarAttributeList[i].mName,"NULL");
        mCarAttributeList[i].mSpeed = 0.0f;
        mCarAttributeList[i].mAcceleration = 0.0f;
        mCarAttributeList[i].mToughness = 0.0f;
        mCarAttributeList[i].mStability = 0.0f;
    }
    mCarAttributeRecordIndex = 0;
}



CarAttributeRecord* RewardsManager::GetCarAttributeRecord(char* carname)
{
    rAssert( mScriptLoaded );

    for (int i=0;i <MAX_CAR_ATTRIBUTE_RECORDS;i++)
    {
        if (strcmp(mCarAttributeList[i].mName,carname) == 0 )
        {
            return &(mCarAttributeList[i]);
        }
    }
    return NULL;
}

float RewardsManager::ComputeOverallCarRating( CarAttributeRecord* carStats )
{
    rAssert( carStats != NULL );

    // TC: [TODO] need to get a designer to come up w/ a proper formula
    //
    return (carStats->mAcceleration + carStats->mSpeed + carStats->mStability + carStats->mToughness) / 4.0f;
}

int RewardsManager::GetNumberOfTokensInLevel(int level)
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return 0;
    }
    return spInstance->mRewardsList[level].mMaxTokensInLevel;
}

void RewardsManager::SetTokensInLevel(int level,int tokens)
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return;
    }
    spInstance->mRewardsList[level].mMaxTokensInLevel = tokens;
}

//returns the number of tokens a event should generate. Ie breaking glass,bee cam etc.
//I need to determine what to use as input. perhaps a event trigger is the best way.???
int RewardsManager::GenerateTokens( )
{
    //
    int tokens = 5;    

    return tokens;
}

void RewardsManager::InitTokenStore()
{
    for (int i =0; i<MAX_LEVELS;i++)
    {
        TokenStoreInventory& inventory = mLevelTokenStoreList[i];
        for( std::size_t j = 0; j < inventory.mInventoryList.size(); ++j )
        {
            delete inventory.mInventoryList[ j ];
        }
        inventory.mInventoryList.clear();
        inventory.mCounter =0;
        mLevelTokenStoreSearchIndex[ i ] = 0;
    }
}


int RewardsManager::AddMerchandise(char* name,char* filename,Reward::eRewardType rtype,int level,int cost,Merchandise::eSellerType sellerType)
{
    // Reject out-of-range levels before touching the per-level arrays.
    if( level < 0 || level >= MAX_LEVELS )
    {
        return -1;
    }

    const bool expandedLimits = ModHackManager::IsIncreasedRewardLimitsEnabled();
    TokenStoreInventory& inventory = mLevelTokenStoreList[level];

    // Without IncreasedRewardLimits keep the original caps exactly: at most
    // 8 merchandise entries and at most 3 interior skins (the gallery slots).
    if( !expandedLimits && inventory.mCounter >= MAX_INVENTORY )
    {
        return -1;
    }
    if( !expandedLimits && sellerType == Merchandise::SELLER_INTERIOR )
    {
        int interiorCount = 0;
        for( std::size_t i = 0; i < inventory.mInventoryList.size(); ++i )
        {
            if( inventory.mInventoryList[ i ]->GetSellerType() ==
                Merchandise::SELLER_INTERIOR )
            {
                ++interiorCount;
            }
        }
        if( interiorCount >= RewardLimits::MAX_INTERIOR_MERCHANDISE )
        {
            rDebugPrintf( "RewardsManager: interior merchandise limit reached "
                          "for level %d; '%s' ignored.\n", level, name );
            return -1;
        }
    }
    // Hard safety ceiling even with the hack requested; real mods stay well
    // below it and the vector itself has no fixed slot count.
    if( inventory.mInventoryList.size() >= 1024u )
    {
        rDebugPrintf( "RewardsManager: inventory safety ceiling reached for "
                      "level %d; '%s' ignored.\n", level, name );
        return -1;
    }

    Merchandise* merchandise = new (GMA_PERSISTENT) Merchandise;
    merchandise->SetName(name);
    merchandise->SetLevel(level);
    merchandise->SetFilename(filename);
    merchandise->SetRewardType(rtype);
    merchandise->SetCost(cost);
    merchandise->SetSellerType(sellerType);
    inventory.mInventoryList.push_back( merchandise );
    inventory.mCounter = static_cast< int >( inventory.mInventoryList.size() );
    // Totals are counted once in BindReward(), which also runs for non-sale
    // rewards; AddMerchandise is called just before it for "forsale" entries.
    return 0;
}


TokenStoreInventory* RewardsManager::GetTokenStoreInventoryList(int level)
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return NULL;
    }
    return &(mLevelTokenStoreList[level]);
}


Merchandise* RewardsManager::GetMerchandise(int level,const char* name)
{
    if( level < 0 || level >= MAX_LEVELS || name == NULL )
    {
        return NULL;
    }
    const TokenStoreInventory& inventory = mLevelTokenStoreList[level];
    for (std::size_t i=0; i< inventory.mInventoryList.size();i++)
    {
        if(strcmp (name,inventory.mInventoryList[i]->GetName())==0)
        {
            return inventory.mInventoryList[i];
        }
    }
    //got to the end of the array and no match return NULL
    return NULL;
}


Merchandise* RewardsManager::GetMerchandise(int level,int index)
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return NULL;
    }
    const TokenStoreInventory& inventory = mLevelTokenStoreList[level];
    if ( (index >= 0 ) && (index < static_cast<int>( inventory.mInventoryList.size() ) ) )
    {
        return inventory.mInventoryList[index];
    }
    else
    {
        //got to the end of the array and no match return NULL
        return NULL;
    }
}



int RewardsManager::GetMerchandiseIndex(int level,const char* name)
{
    if( level < 0 || level >= MAX_LEVELS || name == NULL )
    {
        return -1;
    }
    const TokenStoreInventory& inventory = mLevelTokenStoreList[level];
    for (std::size_t i=0; i< inventory.mInventoryList.size();i++)
    {
        if(strcmp (name,inventory.mInventoryList[i]->GetName())==0)
        {
            return static_cast<int>( i );
        }
    }
    //got to the end of the array and no match return NULL
    return -1;
}

Merchandise*
RewardsManager::FindFirstMerchandise( int level, Merchandise::eSellerType sellerType )
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return NULL;
    }
    // reset search index
    //
    mLevelTokenStoreSearchIndex[ level ] = 0;

    return( this->FindNextMerchandise( level, sellerType ) );
}

Merchandise*
RewardsManager::FindNextMerchandise( int level, Merchandise::eSellerType sellerType )
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return NULL;
    }
    for( int i = mLevelTokenStoreSearchIndex[ level ];
         i < static_cast< int >( mLevelTokenStoreList[level].mInventoryList.size() );
         i++ )
    {
        // search for next merchandise w/ specified seller type
        //
        Merchandise* merchandise = this->GetMerchandise( level, i );
        if( merchandise->GetSellerType() == sellerType )
        {
            // found it! update current search index
            //
            mLevelTokenStoreSearchIndex[ level ] = i + 1;

            // return reference to merchandise
            //
            return merchandise;
        }
    }

    // merchandise not found, return NULL
    //
    return NULL;
}

bool RewardsManager::BuyMerchandise(int level,const char* name)
{
    Merchandise* pMerchandise =NULL;
    pMerchandise = GetMerchandise(level,name);

    if ( pMerchandise == NULL)
    {
        //you asserted here because you are trying to buy an item that doesn't exist
        rTuneAssert(0);
        return false;
    }
    
    //check if the player has enough tokens to buy the item.    
    int index = -1;
    index = GetMerchandiseIndex(level,name);

    //if index is -1 we have a problem. chuck
    rTuneAssert(index != -1);

    if (GetCharacterSheetManager()->GetNumberOfTokens((RenderEnums::LevelEnum) level) < pMerchandise->GetCost() )
    {
        //player doesn't have enough tokens to buy the item 
        return false;
    }
    else
    {
        pMerchandise->UnlockReward();
        GetCharacterSheetManager()->SubtractTokens((RenderEnums::LevelEnum) level,pMerchandise->GetCost());
        GetCharacterSheetManager()->SetPurchasedRewards( (RenderEnums::LevelEnum) level,index);
        return true;
    }
    
}
    
/*
bool RewardsManager::BuyMerchandise(int level,int index)
{
    Merchandise* pMerchandise =NULL;
    pMerchandise = GetMerchandise(level,index);

    if ( pMerchandise == NULL)
    {
        //you asserted here because you are trying to buy an item that doesn't exist
        rTuneAssert(0);
        return false;
    }
    else
    {
        //check if player has enough tokens to buy the object.
        if (GetCharacterSheetManager()->GetNumberOfTokens((RenderEnums::LevelEnum) level) < pMerchandise->GetCost() )
        {
            //player doesn't have enough tokens to buy the item 
            return false;
        }
        else
        {
            pMerchandise->UnlockReward();
            GetCharacterSheetManager()->SubtractTokens((RenderEnums::LevelEnum) level,pMerchandise->GetCost());
            GetCharacterSheetManager()->SetPurchasedRewards( (RenderEnums::LevelEnum) level,index);
            return true;
        }
    }
}
*/


//******************************************************************************
//
// Private Member Functions
//
//******************************************************************************


//==============================================================================
// RewardsManager::RewardsManager
//==============================================================================
//
// Description: Constructor.
//
// Parameters:  None.
//
// Return:      N/A.
//
//==============================================================================// 
RewardsManager::RewardsManager() :
    mScriptLoaded( false )
{

   InitRewards();
   InitCarAttributeRecords();
   InitTokenStore();
   mUpdateQue = 0;
}


//==============================================================================
// RewardsManager::~RewardsManager
//==============================================================================
//
// Description: Destructor.
//
// Parameters:  None.
//
// Return:      N/A.
//
//==============================================================================// 
RewardsManager::~RewardsManager()
{
    for (int i = 0; i < MAX_LEVELS+1; i++)
    {
        delete mRewardsList[i].mBonusMission;
        delete mRewardsList[i].mStreetRace;
        delete mRewardsList[i].mCards;       
        delete mRewardsList[i].mDefaultCar;
        delete mRewardsList[i].mDefaultSkin;
        delete mRewardsList[i].mGoldCards;
    }
    
    for (int i =0; i<MAX_LEVELS;i++)
    {
        TokenStoreInventory& inventory = mLevelTokenStoreList[i];
        inventory.mCounter =0;
        for (std::size_t j=0;j< inventory.mInventoryList.size();j++)
        {
            delete inventory.mInventoryList[j];
        }
        inventory.mInventoryList.clear();
    }

    
}



void RewardsManager::NameCheck(char* name)
{
    rTuneAssertMsg(strlen( name ) < 16,"ERROR: Name is greater than 16 chars! \n");
}


void RewardsManager::FileNameCheck(char* filename)
{
    rTuneAssertMsg(strlen( filename ) < 64,"ERROR: FileName is greater than 64 chars! \n");
}

bool RewardsManager::LevelCheck(int level)
{
    bool success;
    if (level > -1 && level <= MAX_LEVELS)
        success = true;
    else
        success = false;

    rTuneAssertMsg(success,"Level is either less than 0 or Greater than 7! \n");

    return success;
}



//Inc the Internal Update Counter. This will be called from the LoadChararctersheet complete method.
void RewardsManager::IncUpdateQue()
{
    mUpdateQue++;
}

//The method is called from the FE context. 
int RewardsManager::SynchWithCharacterSheet()
{
    //if our que is greater than 0 than means the charactersheet has been loaded
    //so we needed call the charactersheetsmanager, and update the RewardManager

    if (mUpdateQue > 0)
    {
        GetCharacterSheetManager()->UpdateRewardsManager();
        mUpdateQue--;
        return 0;
    }
    else
    {
        return 0;
    }
}

void RewardsManager::UpdateCustomQuestRewards( int level )
{
    if( !mScriptLoaded || level < 0 || level >= MAX_LEVELS )
    {
        return;
    }
    CharacterSheetManager* sheet = GetCharacterSheetManager();
    if( sheet == NULL )
    {
        return;
    }

    Reward* wasps = mRewardsList[ level ].mWasps;
    if( wasps != NULL && wasps->GetName() != NULL &&
        strcmp( wasps->GetName(), "NULL" ) != 0 )
    {
        const int total = GetTotalWasps( level );
        const int destroyed = sheet->QueryNumWaspsDestroyed(
            static_cast< RenderEnums::LevelEnum >( level ) );
        if( total > 0 && destroyed >= total )
        {
            wasps->UnlockReward();
        }
        else
        {
            wasps->LockReward();
        }
    }

    Reward* busted = mRewardsList[ level ].mBusted;
    if( busted != NULL && busted->GetName() != NULL &&
        strcmp( busted->GetName(), "NULL" ) != 0 &&
        CustomRewardQuestSupportHack::IsEnabled() )
    {
        const int required = mRewardsList[ level ].mBustedRequiredCount > 0
            ? mRewardsList[ level ].mBustedRequiredCount : 1;
        if( CustomRewardQuestSupportHack::GetBustedCount( level ) >= required )
        {
            busted->UnlockReward();
        }
        else
        {
            busted->LockReward();
        }
    }
}

// Set/Get Methods for Total Gags in Level
//
void
RewardsManager::SetTotalGags( int level, int numGags )
{
    spInstance->mRewardsList[ level ].mTotalGagsInLevel = numGags;
}

int
RewardsManager::GetTotalGags( int level ) const
{
    return spInstance->mRewardsList[ level ].mTotalGagsInLevel;
}

// Set/Get Methods for Total Wasps in Level
//
void
RewardsManager::SetTotalWasps( int level, int numWasps )
{
    spInstance->mRewardsList[ level ].mTotalWaspsInLevel = numWasps;
}

int
RewardsManager::GetTotalWasps( int level ) const
{
    return spInstance->mRewardsList[ level ].mTotalWaspsInLevel;
}

int
RewardsManager::GetTotalSkinsInLevel( int level ) const
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return 0;
    }
    return spInstance->mRewardsList[ level ].mTotalSkinsInLevel;
}

int
RewardsManager::GetTotalCarsInLevel( int level ) const
{
    if( level < 0 || level >= MAX_LEVELS )
    {
        return 0;
    }
    return spInstance->mRewardsList[ level ].mTotalCarsInLevel;
}

