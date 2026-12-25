//===========================================================================
// Copyright (C) 2000 Radical Entertainment Ltd.  All rights reserved.
//
// Component:   CGuiScreenPhoneBooth
//
// Description: Implementation of the CGuiScreenPhoneBooth class.
//
// Authors:     Tony Chu
//
// Revisions		Date			Author	    Revision
//                  2002/08/21      TChu        Created for SRR2
//
//===========================================================================

//===========================================================================
// Includes
//===========================================================================
#include <SDL.h>

#include <presentation/gui/ingame/guiscreenphonebooth.h>
#include <presentation/gui/ingame/guiscreenhud.h>
#include <presentation/gui/utility/specialfx.h>
#include <presentation/gui/guimenu.h>
#include <presentation/gui/guitextbible.h>
#include <modhacks/ModHackManager.h>

#include <ai/actionbuttonhandler.h>
#include <camera/relativeanimatedcam.h>
#include <camera/supercam.h>
#include <camera/supercammanager.h>
#include <cheats/cheatinputsystem.h>
#include <events/eventmanager.h>
#include <memory/srrmemory.h>
#include <mission/gameplaymanager.h>
#include <mission/missionmanager.h>
#include <mission/rewards/rewardsmanager.h>
#include <mission/rewards/reward.h>
#include <mission/charactersheet/charactersheetmanager.h>
#include <sound/soundmanager.h>
#include <worldsim/character/charactermanager.h>
#include <worldsim/character/character.h>
#include <worldsim/coins/coinmanager.h>
#include <worldsim/vehiclecentral.h>

#include <Screen.h>
#include <App.h>
#include <Drawable.h>
#include <Polygon.h>
#include <Page.h>
#include <Layer.h>
#include <Group.h>
#include <Sprite.h>
#include <Text.h>
#include <Pure3dObject.h>

#include <p3d/sprite.hpp>
#include <p3d/anim/cameraanimation.hpp>
#include <p3d/anim/multicontroller.hpp>
#include <p3d/camera.hpp>
#include <p3d/drawable.hpp>
#include <pddi/pddishade.hpp>
#include <p3d/utility.hpp>

#include <raddebug.hpp> // Foundation

#include <string>
#include <string.h>

//===========================================================================
// Global Data, Local Data, Local Classes
//===========================================================================
#ifdef RAD_WIN32
const float VEHICLE_CORRECTION_SCALE = 0.93f;
const float VEHICLE_DAMAGED_CORRECTION_SCALE = 0.93f;
const float HUSK_CORRECTION_SCALE = 1.4f;
#else
const float VEHICLE_CORRECTION_SCALE = 1.0f / 0.75f;
const float VEHICLE_DAMAGED_CORRECTION_SCALE = 1.0f / 0.5f;
const float HUSK_CORRECTION_SCALE = 1.0f / 0.5f;
#endif

const float VEHICLE_LOCKED_IMAGE_ALPHA = 0.5f;

const char* PHONE_BOOTH_3D_INVENTORY_SECTION = "FE_PhoneBooth3DScreen";
const char* PHONE_BOOTH_3D_BGD_DRAWABLE = "Pedestal_Scenegraph";
const char* PHONE_BOOTH_3D_BGD_CAMERA = "Pedestal_Camera";
const char* PHONE_BOOTH_3D_BGD_MULTICONTROLLER = "Pedestal_MasterController";
const float PHONE_BOOTH_3D_DEFAULT_RADIUS = 3.6f;

const tUID CHARACTER_VEHICLE_NAMES[] =
{
    tEntity::MakeUID( "apu_v" ),
    tEntity::MakeUID( "bart_v" ),
    tEntity::MakeUID( "comic_v" ),
    tEntity::MakeUID( "cletu_v" ),
    tEntity::MakeUID( "frink_v" ),
    tEntity::MakeUID( "gramp_v" ),
    tEntity::MakeUID( "homer_v" ),
    tEntity::MakeUID( "lisa_v" ),
    tEntity::MakeUID( "marge_v" ),
    tEntity::MakeUID( "skinn_v" ),
    tEntity::MakeUID( "smith_v" ),
    tEntity::MakeUID( "snake_v" ),
    tEntity::MakeUID( "wiggu_v" ),

    0 // dummy terminator
};

const int NUM_CHARACTER_VEHICLE_NAMES =
    sizeof( CHARACTER_VEHICLE_NAMES ) / sizeof( CHARACTER_VEHICLE_NAMES[ 0 ] ) - 1;

static char LowerAscii( char c )
{
    return ( c >= 'A' && c <= 'Z' )
        ? static_cast< char >( c - 'A' + 'a' ) : c;
}

static bool PhoneShopNamesEqual( const char* a, const char* b )
{
    if( a == NULL || b == NULL )
    {
        return false;
    }
    while( *a != '\0' && *b != '\0' )
    {
        if( LowerAscii( *a ) != LowerAscii( *b ) )
        {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static int FindPreviewVehicleIndex( const PreviewObject* vehicles, int count,
                                    const char* name )
{
    for( int i = 0; i < count; ++i )
    {
        if( PhoneShopNamesEqual( vehicles[ i ].name, name ) )
        {
            return i;
        }
    }
    return -1;
}

static bool IsPhoneShopItemExcluded(
    const std::vector< CustomShopSupportHack::ShopItem >& excluded,
    const char* name )
{
    for( std::size_t i = 0; i < excluded.size(); ++i )
    {
        if( PhoneShopNamesEqual( excluded[ i ].name.c_str(), name ) )
        {
            return true;
        }
    }
    return false;
}

static const CustomShopSupportHack::ShopItem* FindPhoneShopItem(
    const std::vector< CustomShopSupportHack::ShopItem >& items,
    const char* name )
{
    for( std::size_t i = 0; i < items.size(); ++i )
    {
        if( PhoneShopNamesEqual( items[ i ].name.c_str(), name ) )
        {
            return &items[ i ];
        }
    }
    return NULL;
}

// Looks up a vehicle Reward across all levels so IncludedItems/FreeItems can
// add cars that are normally outside the current highest-level phone booth
// list without losing their unlock state or metadata.
static Reward* FindBoundVehicleReward( const char* name )
{
    if( name == NULL || name[ 0 ] == '\0' )
    {
        return NULL;
    }
    RewardsManager* rewards = GetRewardsManager();
    if( rewards == NULL )
    {
        return NULL;
    }
    for( int level = 0; level < 7; ++level )
    {
        for( int quest = static_cast< int >( Reward::eBlank ) + 1;
             quest < static_cast< int >( Reward::NUM_QUESTS ); ++quest )
        {
            Reward* reward = rewards->GetReward(
                level, static_cast< Reward::eQuestType >( quest ) );
            if( reward != NULL &&
                reward->GetRewardType() == Reward::ALT_PLAYERCAR &&
                PhoneShopNamesEqual( reward->GetName(), name ) )
            {
                return reward;
            }
        }
        Reward* merchandise = rewards->GetMerchandise( level, name );
        if( merchandise != NULL &&
            PhoneShopNamesEqual( merchandise->GetName(), name ) )
        {
            return merchandise;
        }
    }
    return NULL;
}

static int GetVehicleIndex( const char* vehicleName )
{
    int vehicleIndex = -1;

    tUID vehicleNameUID = tEntity::MakeUID( vehicleName );

    for( int i = 0; i < NUM_CHARACTER_VEHICLE_NAMES; i++ )
    {
        if( CHARACTER_VEHICLE_NAMES[ i ] == vehicleNameUID )
        {
            // found it!
            //
            vehicleIndex = i;

            // stop searching
            //
            break;
        }
    }

    return vehicleIndex;
}

#ifdef SRR2_OVERRIDE_CAR_SELECTION
    const char* OVERRIDE_VEHICLE_NAMES[] =
    {
        "snake_v", 
        "bookb_v", 
        "marge_v", 
        "carhom_v",
		"krust_v", 
        "bbman_v", 
        "elect_v", 
        "famil_v", 
        "bart_v",  
		"scorp_v", 
		"honor_v", 
        "hbike_v", 
        "frink_v", 
 		"comic_v", 
        "lisa_v",  
        "smith_v", 
        "mrplo_v", 
        "fone_v",  
		"cletu_v", 
		"apu_v",   
		"plowk_v", 
       	"wiggu_v", 
		"otto_v",  
        "moe_v",   
		"skinn_v", 
		"homer_v", 
        "zombi_v", 
        "burns_v", 
		"willi_v", 
        "gramp_v", 
        "gramR_v", 

        "atv_v",   
        "knigh_v", 
        "mono_v",  
	    "oblit_v", 
        "hype_v",  
        "dune_v",  
        "rocke_v", 

		"cArmor",  
        "cCellA",  
        "cCellB",  
        "cCellC",  
        "cCellD",  
		"cSedan",  
		"cCola",   
        "cCube",   
        "cCurator",
        "cDonut",  
        "cDuff",   
        "cBlbart", 
		"cHears",  
        "cKlimo",  
        "cLimo",   
		"cMilk",   
        "cNerd",   
        "cNonup",  
        "cPolice", 
        "cVan",    

        //"huskA",   
        "compactA",
        "minivanA",
        "pickupA", 
        "sedanA",  
        "sedanB",  
        "sportsA", 
        "sportsB", 
        "wagonA",  
		"SUVA",    
        "taxiA",   
        "coffin",  
        "ship",    
        "hallo",   
        "witchcar",

        "ambul",   
        "burnsarm",
        "fishtruc",
        "garbage", 
        "icecream",
        "IStruck", 
        "nuctruck",
        "pizza",   
        "schoolbu",
        "votetruc",
        "glastruc",
        "cFire_v",
        "cBone",
        "redbrick",

        "" // dummy terminator
    };

    const unsigned int NUM_OVERRIDE_VEHICLES =
        sizeof( OVERRIDE_VEHICLE_NAMES ) / sizeof( OVERRIDE_VEHICLE_NAMES[ 0 ] ) - 1;

    const char* VEHICLES_DIR = "art\\cars\\";

    int CGuiScreenPhoneBooth::s_currentDebugVehicleSelection = 0;
    unsigned CGuiScreenPhoneBooth::s_currentTeleportSelection = 0;
#endif

namespace
{
    // The port widescreen baseline shrinks the FE canvas horizontally with
    // WIDE_SCREEN_CORRECTION_SCALE; AspectRatioSupport instead fits the canvas
    // with its own per-axis scale. PhoneBooth uses a single stretched
    // backdrop, so cancel whichever canvas fit transform is active around the
    // design-space centre and leave the polygon filling the viewport.
    const float PHONE_BOOTH_WIDESCREEN_CORRECTION_SCALE =
        ( 4.0f / 3.0f ) * ( 9.0f / 16.0f );

    void StretchPhoneBoothBackdrop( Scrooby::Drawable* backdrop,
                                    bool isHud )
    {
        if( backdrop == NULL )
        {
            return;
        }

        Scrooby::App* app = Scrooby::App::GetInstance();
        if( app == NULL )
        {
            return;
        }

        const int screenWidth = static_cast< int >( app->GetScreenWidth() );
        const int screenHeight = static_cast< int >( app->GetScreenHeight() );
        if( screenWidth <= 0 || screenHeight <= 0 )
        {
            return;
        }

        float layerScaleX = 1.0f;
        float layerScaleY = 1.0f;
        if( ModHackManager::IsAspectRatioSupportEnabled() )
        {
            float designAspect = 4.0f / 3.0f;
            if( app->GetScreenHeight() > 0.0f )
            {
                designAspect = app->GetScreenWidth() / app->GetScreenHeight();
            }
            float scaleX = 1.0f;
            float scaleY = 1.0f;
            if( ModHackManager::GetAspectRatioSupportFeScale(
                    isHud, designAspect, scaleX, scaleY ) )
            {
                layerScaleX = scaleX;
                layerScaleY = scaleY;
            }
        }
        else if( p3d::display != NULL && p3d::display->IsWidescreen() )
        {
            layerScaleX = PHONE_BOOTH_WIDESCREEN_CORRECTION_SCALE;
            layerScaleY = 1.0f;
        }

        backdrop->ResetTransformation();
        if( layerScaleX <= 0.001f || layerScaleY <= 0.001f )
        {
            return;
        }
        const float invX = 1.0f / layerScaleX;
        const float invY = 1.0f / layerScaleY;
        if( invX == 1.0f && invY == 1.0f )
        {
            return;
        }

        const int screenWidthBy2 = screenWidth / 2;
        const int screenHeightBy2 = screenHeight / 2;
        backdrop->Translate( -screenWidthBy2, -screenHeightBy2 );
        backdrop->Scale( invX, invY, 1.0f );
        backdrop->Translate( screenWidthBy2, screenHeightBy2 );
    }
}

//===========================================================================
// CGuiScreenPhoneBooth::
//===========================================================================

//===========================================================================
// CGuiScreenPhoneBooth::CGuiScreenPhoneBooth
//===========================================================================
// Description: Constructor.
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
CGuiScreenPhoneBooth::CGuiScreenPhoneBooth
(
    Scrooby::Screen* pScreen,
	CGuiEntity* pParent
)
:   IGuiScreenRewards( pScreen,
                       pScreen->GetPage( "PhoneBooth" ),
                       pParent,
                       GUI_SCREEN_ID_PHONE_BOOTH ),
    m_damagedInfo( NULL ),
    m_vehicleDamaged( NULL ),
    m_repairCostInfo( NULL ),
    m_vehicleRepairCost( NULL ),
    m_use3DPreview( false ),
    m_is3DBackgroundLoading( false ),
    m_is3DBackgroundLoaded( false )
{
MEMTRACK_PUSH_GROUP( "CGUIScreenPhoneBooth" );
    // Retrieve the Scrooby drawing elements.
    //
    Scrooby::Page* pPage = m_pScroobyScreen->GetPage( "PhoneBooth" );
	rAssert( pPage != NULL );

#ifdef RAD_WIN32
    m_leftArrow = pPage->GetGroup( "Arrows" )->GetSprite( "LeftArrow" );
    m_rightArrow = pPage->GetGroup( "Arrows" )->GetSprite( "RightArrow" );
    m_leftArrow->ScaleAboutCenter( 1.3f );
    m_rightArrow->ScaleAboutCenter( 1.3f );
#endif

    // get vehicle damaged info
    //
    m_damagedInfo = pPage->GetGroup( "DamagedInfo" );
    rAssert( m_damagedInfo != NULL );
    m_vehicleDamaged = m_damagedInfo->GetText( "VehicleDamaged_Value" );

    m_repairCostInfo = m_damagedInfo->GetGroup( "RepairCostInfo" );
    rAssert( m_repairCostInfo != NULL );
    m_vehicleRepairCost = m_repairCostInfo->GetText( "CostToFix_Value" );

    // always show vehicle stats
    //
    rAssert( m_statsOverlay != NULL );
    m_statsOverlay->SetVisible( true );

#ifdef PAL
    // re-position damaged info text
    //
    const int DAMAGED_INFO_TRANSLATE_X = +60;

    m_vehicleDamaged->ResetTransformation();
    m_vehicleDamaged->Translate( DAMAGED_INFO_TRANSLATE_X, 0 );

    m_vehicleRepairCost->ResetTransformation();
    m_vehicleRepairCost->Translate( DAMAGED_INFO_TRANSLATE_X, 0 );

    Scrooby::Text* repairCostCoins = m_repairCostInfo->GetText( "Coins" );
    if( repairCostCoins != NULL )
    {
        repairCostCoins->ResetTransformation();
        repairCostCoins->Translate( DAMAGED_INFO_TRANSLATE_X, 0 );
#ifdef RAD_WIN32
        repairCostCoins->Translate( 70, 0 );
        repairCostCoins->ScaleAboutCenter( 0.5f );
#endif
    }

    // move stats over to the left a bit to avoid safe zone
    // boundary clipping
    //
    m_statsOverlay->ResetTransformation();
    m_statsOverlay->Translate( -15, 0 );

    // scale-down vehicle name a bit
    //
    m_previewName->ResetTransformation();
    m_previewName->ScaleAboutCenter( 0.9f );
#endif // PAL

    // PhoneBooth uses a single backdrop stretched to the whole viewport.
    // Hide the authored side-fill bands and the extra glow/overlay image
    // layers so they cannot leave side stripes or fade separately from the
    // main background.
    Scrooby::Polygon* bgColour = pPage->GetPolygon( "BGColour" );
    if( bgColour != NULL )
    {
        StretchPhoneBoothBackdrop( bgColour, this->IsHudScreen() );
    }

    Scrooby::Polygon* sideBg = pPage->GetPolygon( "BGColourWideScreenL" );
    if( sideBg != NULL )
    {
        sideBg->SetVisible( false );
    }
    sideBg = pPage->GetPolygon( "BGColourWideScreenR" );
    if( sideBg != NULL )
    {
        sideBg->SetVisible( false );
    }

    Scrooby::Sprite* spotLight = pPage->GetSprite( "Spotlight" );
    if( spotLight != NULL )
    {
        spotLight->SetVisible( false );
    }
    spotLight = pPage->GetSprite( "Overlay" );
    if( spotLight != NULL )
    {
        spotLight->SetVisible( false );
    }

    rAssert( m_pRewardsMenu != NULL );
    m_pRewardsMenu->SetHighlightColour( false, tColour( 255, 255, 255 ) );
    m_pRewardsMenu->Reset();

    this->AutoScaleFrame( pPage );

#ifdef SRR2_OVERRIDE_CAR_SELECTION
    pPage = m_pScroobyScreen->GetPage( "CarSelect" );
    if( pPage != NULL )
    {
        m_carSelectOverlay = pPage->GetLayerByIndex( 0 );
        rAssert( m_carSelectOverlay );
    }

    // Create a menu.
    //
    m_pMenu = new CGuiMenu( this );
    rAssert( m_pMenu != NULL );

    // Add menu items
    //
    m_pMenu->AddMenuItem( pPage->GetText( "Car" ),
                          pPage->GetText( "Car_Value" ) );

    // clamp number of vehicle selections w/ only what's available
    //
    m_pMenu->SetSelectionValueCount( 0, NUM_OVERRIDE_VEHICLES );

    // wrap vehicle names
    //
    Scrooby::Text* vehicleNames = dynamic_cast<Scrooby::Text*>( m_pMenu->GetMenuItem( 0 )->GetItemValue() );
    rAssert( vehicleNames != NULL );
    vehicleNames->SetTextMode( Scrooby::TEXT_WRAP );

    m_menuTeleport = false;
#endif

    p3d::inventory->AddSection( PHONE_BOOTH_3D_INVENTORY_SECTION );

MEMTRACK_POP_GROUP("CGUIScreenPhoneBooth");
}

//===========================================================================
// CGuiScreenPhoneBooth::~CGuiScreenPhoneBooth
//===========================================================================
// Description: Destructor.
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
CGuiScreenPhoneBooth::~CGuiScreenPhoneBooth()
{
    ModHackManager::ClearActivePhoneBooth();
    this->ClearShopVehicleRewards();
    this->Unload3DBackground();
    p3d::pddi->DrawSync();
    p3d::inventory->DeleteSection( PHONE_BOOTH_3D_INVENTORY_SECTION );

#ifdef SRR2_OVERRIDE_CAR_SELECTION
    if( m_pMenu != NULL )
    {
        delete m_pMenu;
        m_pMenu = NULL;
    }
#endif
}

Reward* CGuiScreenPhoneBooth::CreateShopVehicleReward(
    const char* name, int level, const char* filename, bool unlocked )
{
    if( name == NULL || name[ 0 ] == '\0' ||
        filename == NULL || filename[ 0 ] == '\0' )
    {
        return NULL;
    }
    char nameBuffer[ 16 ];
    strncpy( nameBuffer, name, sizeof( nameBuffer ) );
    nameBuffer[ sizeof( nameBuffer ) - 1 ] = '\0';
    char fileBuffer[ 64 ];
    strncpy( fileBuffer, filename, sizeof( fileBuffer ) );
    fileBuffer[ sizeof( fileBuffer ) - 1 ] = '\0';

    Reward* reward = new (GMA_LEVEL_OTHER) Reward();
    reward->SetName( nameBuffer );
    reward->SetLevel( level );
    reward->SetRewardType( Reward::ALT_PLAYERCAR );
    reward->SetQuestType( Reward::eBlank );
    reward->SetFilename( fileBuffer );
    // The preview's isUnlocked flag is set explicitly by the caller. Avoid
    // UnlockReward() here because its car branch mutates the character sheet
    // during menu construction.
    (void)unlocked;
    m_shopPreviewRewards.push_back( reward );
    return reward;
}

void CGuiScreenPhoneBooth::ClearShopVehicleRewards()
{
    for( std::size_t i = 0; i < m_shopPreviewRewards.size(); ++i )
    {
        delete m_shopPreviewRewards[ i ];
    }
    m_shopPreviewRewards.clear();
}

int CGuiScreenPhoneBooth::GetShopRepairCost( const char* name,
                                             int fallback ) const
{
    CustomShopSupportHack::PhoneBoothConfig config;
    const int level =
        static_cast< int >( GetGameplayManager()->GetCurrentLevelIndex() );
    if( ModHackManager::GetActivePhoneBoothConfig( level, config ) )
    {
        const CustomShopSupportHack::ShopItem* item =
            FindPhoneShopItem( config.freeItems, name );
        if( item == NULL )
        {
            item = FindPhoneShopItem( config.includedItems, name );
        }
        if( item != NULL && item->hasRepairCost )
        {
            return item->repairCost;
        }
    }
    return fallback;
}

//===========================================================================
// CGuiScreenPhoneBooth::HandleMessage
//===========================================================================
// Description: 
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
void CGuiScreenPhoneBooth::HandleMessage
(
	eGuiMessage message, 
	unsigned int param1,
	unsigned int param2 
)
{
    if( m_isLoading )
    {
        if( message == GUI_MSG_CONTROLLER_SELECT ||
            message == GUI_MSG_CONTROLLER_BACK )
        {
            // don't allow user to select or back out of screen
            // during loading
            //
            return;
        }
    }

    rAssert( m_pRewardsMenu != NULL );
    if( m_pRewardsMenu->HasSelectionBeenMade() || m_isLoadingReward )
    {
        if( this->IsControllerMessage( message ) )
        {
            // selection has already been made or reward is currently loading,
            // ignore all controller inputs
            //
            return;
        }
    }

#ifdef SRR2_OVERRIDE_CAR_SELECTION
    if( m_state == GUI_WINDOW_STATE_RUNNING )
    {
        if( message == GUI_MSG_CONTROLLER_L1 || message == GUI_MSG_CONTROLLER_R1 )
        {
#ifdef FINAL
            if( GetCheatInputSystem()->IsCheatEnabled( CHEAT_ID_UNLOCK_VEHICLES ) &&
                GetCharacterSheetManager()->QueryPercentGameCompleted() > 99.999f )
#endif
            {
                rAssert( m_carSelectOverlay != NULL );

                // toggle visibility of car selection overlay
                //
                m_carSelectOverlay->SetVisible( !m_carSelectOverlay->IsVisible() );

                if( m_carSelectOverlay->IsVisible() )
                {
                    this->SetButtonVisible( BUTTON_ICON_ACCEPT, true );

// Teleportation menu disabled in final build
//#ifndef FINAL
                    m_menuTeleport = (message == GUI_MSG_CONTROLLER_L1);
//#endif
                    Scrooby::Text* menuLabel = dynamic_cast<Scrooby::Text*>( m_pMenu->GetMenuItem( 0 )->GetItem() );
                    rAssert( menuLabel != NULL );

                    HeapMgr()->PushHeap( GMA_LEVEL_HUD );
                    if( !m_menuTeleport )
                    {
                        menuLabel->SetString( 0, "Vehicle:" );
                        m_pMenu->SetSelectionValue( 0, s_currentDebugVehicleSelection );
                    }
                    else
                    {
                        menuLabel->SetString( 0, "Teleport:" );
                        m_pMenu->SetSelectionValue( 0, s_currentTeleportSelection );
                    }
                    HeapMgr()->PopHeap( GMA_LEVEL_HUD );
                }
                else
                {
                    this->SetButtonVisible( BUTTON_ICON_ACCEPT,
                                            this->GetCurrentPreviewObject()->isUnlocked );
                }
            }
        }
    }

    if( m_carSelectOverlay->IsVisible() )
    {
        this->HandleMessageForCar( message, param1, param2 );
    }
    else
#endif
    {
        if( m_state == GUI_WINDOW_STATE_RUNNING )
        {
            switch( message )
            {
                case GUI_MSG_CONTROLLER_SELECT:
                {
                    const PreviewObject* currentPreviewObject = this->GetCurrentPreviewObject();

                    if( currentPreviewObject->isUnlocked )
                    {
                        // check if selecting a damaged out vehicle; if so, reduce current bank
                        // value by repair cost amount
                        //
                        int carIndex = GetCharacterSheetManager()->GetCarIndex( currentPreviewObject->name );
                        if( carIndex >= 0 )
                        {
                            bool isVehicleDamagedOut = ( GetCharacterSheetManager()->GetCarDamageState( carIndex ) == eHusk );
                            if( isVehicleDamagedOut )
                            {
                                int repairCost = GetShopRepairCost(
                                    currentPreviewObject->name,
                                    currentPreviewObject->pReward->
                                        GetRepairCost() );

                                // TC: *** Joe says to always allow car repair, even if user
                                //         doesn't quite have enough money
/*
                                if( GetCoinManager()->GetBankValue() < repairCost )
                                {
                                    // doh... not enough money in the bank to repair damaged vehicle
                                    //
                                    return;
                                }
*/
                                GetCoinManager()->AdjustBankValue( -repairCost );

                                // trigger HUD event
                                //
                                GetEventManager()->TriggerEvent( EVENT_LOST_COINS );

                                //Chuck: Adding Record that the car has full hitpoints restored                               
                                GetCharacterSheetManager()->UpdateCarHealth(carIndex,1.0f);
                            }
                        }

                        Character* pWalkerCharacter = GetCharacterManager()->GetCharacter( 0 );
                        rWarning( pWalkerCharacter != NULL );

                        GetEventManager()->TriggerEvent( EVENT_PHONE_BOOTH_RIDE_REQUEST, reinterpret_cast<void*>( pWalkerCharacter ) );

                        bool isBonusVehicle = (m_previewVehicles[ m_currentPreviewVehicle ].pReward->GetQuestType() == Reward::eBonusMission);
                        if( isBonusVehicle )
                        {
                            Character* pDriverCharacter = NULL;

                            Vehicle* pCurrentVehicle = GetGameplayManager()->GetCurrentVehicle();
                            rAssert( pCurrentVehicle != NULL );

                            bool isNewVehicle = ( strcmp( pCurrentVehicle->GetName(), currentPreviewObject->name ) != 0 );
                            if( !isNewVehicle )
                            {
                                //
                                // Re-requesting old vehicle.  Send some dialogue if there's a driver.
                                //
                                pDriverCharacter = pCurrentVehicle->GetDriver();
                                if( pDriverCharacter != NULL )
                                {
                                    GetEventManager()->TriggerEvent( EVENT_PHONE_BOOTH_OLD_VEHICLE_RESELECTED, pDriverCharacter );
                                }
                            }
                        }
                    }
                    else
                    {
                        GetEventManager()->TriggerEvent( EVENT_FE_LOCKED_OUT );
                        return;
                    }

                    break;
                }
                case GUI_MSG_MENU_SELECTION_MADE:
                {
                    // load selected reward item
                    //
                    this->LoadSelectedReward();

                    break;
                }
                case GUI_MSG_CONTROLLER_LEFT:
                {
                    m_currentPreviewVehicle = (m_currentPreviewVehicle - 1 + m_numPreviewVehicles) % m_numPreviewVehicles;

                    this->On3DModelSelectionChange( &m_previewVehicles[ m_currentPreviewVehicle ] );
                    this->UpdateDamagedInfo();

                    break;
                }
                case GUI_MSG_CONTROLLER_RIGHT:
                {
                    m_currentPreviewVehicle = (m_currentPreviewVehicle + 1 + m_numPreviewVehicles) % m_numPreviewVehicles;

                    this->On3DModelSelectionChange( &m_previewVehicles[ m_currentPreviewVehicle ] );
                    this->UpdateDamagedInfo();

                    break;
                }
                default:
                {
                    break;
                }
            }
        }

	    // Propogate the message up the hierarchy.
	    //
        IGuiScreenRewards::HandleMessage( message, param1, param2 );
    }
}

#ifdef RAD_PC
//===========================================================================
// CGuiScreenPhoneBooth::CheckCursorAgainstHotspots
//===========================================================================
// Description: Checks cursor position against its list of hotspots.
//
// Constraints: None.
//
// Parameters:  float x - The x position of cursor in P3D coordinates.
//              float y - The y position of cursor in P3D coordinates.
//
// Return:      N/A.
//
//===========================================================================
eFEHotspotType CGuiScreenPhoneBooth::CheckCursorAgainstHotspots( float x, float y )
{
    eFEHotspotType hotSpotType = CGuiScreen::CheckCursorAgainstHotspots( x, y );
    if( hotSpotType == HOTSPOT_NONE )
    {
        if( m_leftArrow )
        {
            if( m_leftArrow->IsPointInBoundingRect( x, y ) )
            {
                hotSpotType = HOTSPOT_ARROWLEFT;
            }
        }
        if( m_rightArrow )
        {        
            if( m_rightArrow->IsPointInBoundingRect( x, y ) )
            {
                hotSpotType = HOTSPOT_ARROWRIGHT;
            }
        }

    }
    return hotSpotType;
}
#endif

void CGuiScreenPhoneBooth::OnProcessRequestsComplete( void* pUserData )
{
    if( pUserData == reinterpret_cast< void* >( m_previewBgd ) )
    {
        if( !m_use3DPreview || !m_is3DBackgroundLoading )
        {
            return;
        }
        m_is3DBackgroundLoading = false;
        m_is3DBackgroundLoaded = false;

        p3d::inventory->PushSection();
        p3d::inventory->SelectSection( PHONE_BOOTH_3D_INVENTORY_SECTION );
        const bool currentSectionOnly =
            p3d::inventory->GetCurrentSectionOnly();
        p3d::inventory->SetCurrentSectionOnly( true );

        tDrawable* drawable =
            p3d::find< tDrawable >( PHONE_BOOTH_3D_BGD_DRAWABLE );
        if( drawable != NULL && m_previewBgd != NULL )
        {
            m_previewBgd->SetDrawable( drawable );

            tCamera* camera = p3d::find< tCamera >( PHONE_BOOTH_3D_BGD_CAMERA );
            if( camera != NULL )
            {
                m_previewBgd->SetCamera( camera );
                if( m_previewPedestal != NULL )
                {
                    m_previewPedestal->SetCamera( camera );
                }
                if( m_previewWindow != NULL )
                {
                    m_previewWindow->SetCamera( camera );
                }
            }

            tMultiController* multiController =
                p3d::find< tMultiController >(
                    PHONE_BOOTH_3D_BGD_MULTICONTROLLER );
            m_previewBgd->SetMultiController( multiController );
            m_previewBgd->SetVisible( true );
            m_is3DBackgroundLoaded = true;
        }
        else
        {
            rWarningMsg( false, "*** Can't find 3D phone booth background!" );
        }

        p3d::inventory->SetCurrentSectionOnly( currentSectionOnly );
        p3d::inventory->PopSection();

        if( m_is3DBackgroundLoaded && m_previewPedestal != NULL )
        {
            m_previewPedestal->SetVisible( true );
        }
        return;
    }

    IGuiScreenRewards::OnProcessRequestsComplete( pUserData );
}

void CGuiScreenPhoneBooth::Load3DBackground()
{
    this->Unload3DBackground();
    if( !m_use3DPreview || m_previewBgd == NULL )
    {
        return;
    }
    const std::string backgroundPath =
        ModHackManager::GetPhoneBoothPreviewBackgroundPath();
    if( backgroundPath.empty() )
    {
        return;
    }
    m_previewBgd->SetVisible( false );
    if( m_previewPedestal != NULL )
    {
        m_previewPedestal->SetVisible( false );
    }
    m_is3DBackgroundLoading = true;
    m_is3DBackgroundLoaded = false;
    GetLoadingManager()->AddRequest( FILEHANDLER_PURE3D,
                                     backgroundPath.c_str(),
                                     GMA_LEVEL_MISSION,
                                     PHONE_BOOTH_3D_INVENTORY_SECTION,
                                     PHONE_BOOTH_3D_INVENTORY_SECTION,
                                     this,
                                     reinterpret_cast< void* >( m_previewBgd ) );
}

void CGuiScreenPhoneBooth::Unload3DBackground()
{
    p3d::pddi->DrawSync();

    if( m_previewBgd != NULL )
    {
        m_previewBgd->RemoveLights();
        m_previewBgd->SetDrawable( NULL );
        m_previewBgd->SetCamera( NULL );
        m_previewBgd->SetMultiController( NULL );
        m_previewBgd->SetVisible( false );
    }
    if( m_previewPedestal != NULL )
    {
        m_previewPedestal->RemoveLights();
        m_previewPedestal->SetCamera( NULL );
        m_previewPedestal->SetVisible( false );
    }
    if( m_previewWindow != NULL )
    {
        m_previewWindow->RemoveLights();
        m_previewWindow->SetDrawable( NULL );
        m_previewWindow->SetCamera( NULL );
        m_previewWindow->SetVisible( false );
    }
    p3d::inventory->RemoveSectionElements( PHONE_BOOTH_3D_INVENTORY_SECTION );
    m_is3DBackgroundLoading = false;
    m_is3DBackgroundLoaded = false;
}

//===========================================================================
// CGuiScreenPhoneBooth::InitIntro
//===========================================================================
// Description: 
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
void CGuiScreenPhoneBooth::InitIntro()
{
    IGuiScreenRewards::InitIntro();

    m_use3DPreview = ModHackManager::Is3DPhoneBoothPreviewEnabled() &&
                     m_previewWindow != NULL &&
                     m_previewPedestal != NULL &&
                     m_previewBgd != NULL;
    if( m_use3DPreview )
    {
        this->Load3DBackground();
    }

    // hide lock by default
    //
    rAssert( m_lockedOverlay != NULL );
    m_lockedOverlay->SetVisible( false );

    // set level default vehicle as default garage vehicle selection
    //
    Reward* pDefaultCar = GetRewardsManager()->GetReward( GetGameplayManager()->GetCurrentLevelIndex(),
                                                          Reward::eDefaultCar );
    if( pDefaultCar != NULL )
    {
        for( int i = 0; i < m_numPreviewVehicles; i++ )
        {
            if( m_previewVehicles[ i ].pReward == pDefaultCar )
            {
                m_currentPreviewVehicle = i;

                break;
            }
        }
    }

    this->UpdateDamagedInfo();

    // load current 3D model object
    //
    this->On3DModelSelectionChange( this->GetCurrentPreviewObject() );

    // notify sound manager that game is paused
    //
    GetSoundManager()->OnStoreScreenStart();
}

//===========================================================================
// CGuiScreenPhoneBooth::InitRunning
//===========================================================================
// Description: 
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
void CGuiScreenPhoneBooth::InitRunning()
{
    IGuiScreenRewards::InitRunning();

    CGuiScreenHud::UpdateNumCoinsDisplay( GetCoinManager()->GetBankValue() );
}

//===========================================================================
// CGuiScreenPhoneBooth::InitOutro
//===========================================================================
// Description: 
//
// Constraints:	None.
//
// Parameters:	None.
//
// Return:      N/A.
//
//===========================================================================
void CGuiScreenPhoneBooth::InitOutro()
{
    if( m_isLoadingReward )
    {
        RelativeAnimatedCam::AllowSkipping( true );
        RelativeAnimatedCam::Reset();
        RelativeAnimatedCam::SetCamera( "phonecameraShape" );
        RelativeAnimatedCam::SetMulticontroller( "phonecamera" );
        tCameraAnimationController* camController = p3d::find< tCameraAnimationController >( "CAM_phonecameraShape" );
        
        SuperCam* sc = GetSuperCamManager()->GetSCC( 0 )->GetSuperCam( SuperCam::RELATIVE_ANIMATED_CAM );
        RelativeAnimatedCam* rac = dynamic_cast< RelativeAnimatedCam* >( sc );
        rac->SetCameraAnimationController( camController );
        GetSuperCamManager()->GetSCC( 0 )->SelectSuperCam( SuperCam::RELATIVE_ANIMATED_CAM );
        RelativeAnimatedCam::CheckPendingCameraSwitch();

        GetMissionManager()->Update( 16 );
        GetSuperCamManager()->GetSCC( 0 )->NoTransition();
        GetSuperCamManager()->Update( 16, true );
    }

    CGuiScreenHud::UpdateNumCoinsDisplay( 0, false );

    IGuiScreenRewards::InitOutro();

    if( m_use3DPreview )
    {
        this->Unload3DBackground();
    }

    ModHackManager::ClearActivePhoneBooth();

    // notify sound manager that game is un-paused
    //
    GetSoundManager()->OnStoreScreenEnd();
}

void
CGuiScreenPhoneBooth::On3DModelLoaded( const PreviewObject* previewObject )
{
    if( previewObject == NULL )
    {
        return;
    }
    p3d::pddi->DrawSync();

    if( m_use3DPreview && m_previewWindow != NULL )
    {
        if( m_previewImage != NULL )
        {
            m_previewImage->SetRawSprite( NULL );
            m_previewImage->SetVisible( false );
        }

        tDrawable* drawable = p3d::find< tDrawable >( previewObject->nameModel );
        if( drawable != NULL )
        {
            m_previewWindow->SetDrawable( drawable );

            rmt::Box3D box3D;
            drawable->GetBoundingBox( &box3D );
            float groundOffset = box3D.low.y;

            rmt::Sphere sphere;
            drawable->GetBoundingSphere( &sphere );

            const float configuredRadius =
                ModHackManager::GetPhoneBoothPreviewRadius(
                    PHONE_BOOTH_3D_DEFAULT_RADIUS );
            const float radius = configuredRadius > 0.0f
                ? configuredRadius : PHONE_BOOTH_3D_DEFAULT_RADIUS;

            m_previewWindow->SetDrawableTranslation( 0.0f, -groundOffset, 0.0f );
            m_previewWindow->SetDrawableScale(
                sphere.radius > 0.0f ? radius / sphere.radius : 1.0f );

            if( ModHackManager::GetPhoneBoothPreviewDarkenLockedCars( false ) )
            {
                const tColour tint = previewObject->isUnlocked
                    ? tColour( 255, 255, 255 )
                    : tColour( 128, 128, 128 );
                tShaderColourBroadcast ambient( PDDI_SP_AMBIENT, tint );
                drawable->ProcessShaders( ambient );
                tShaderColourBroadcast diffuse( PDDI_SP_DIFFUSE, tint );
                drawable->ProcessShaders( diffuse );
            }

            m_previewWindow->SetVisible( true );
            if( m_is3DBackgroundLoaded )
            {
                if( m_previewBgd != NULL )
                {
                    m_previewBgd->SetVisible( true );
                }
                if( m_previewPedestal != NULL )
                {
                    m_previewPedestal->SetVisible( true );
                }
            }
        }
        else
        {
            rAssertMsg( false, "*** Can't find 3D model for phone booth preview!" );
        }
        return;
    }

    rAssert( m_previewImage != NULL );
    m_previewImage->SetVisible( true );
    m_previewImage->ResetTransformation();

    // apply alpha to locked vehicles
    //
    m_previewImage->SetAlpha( previewObject->isUnlocked ? 1.0f : VEHICLE_LOCKED_IMAGE_ALPHA );

    CarDamageStateEnum damageState = eNull;
    if( previewObject->isUnlocked )
    {
        int carIndex = GetCharacterSheetManager()->GetCarIndex( previewObject->name );
        if( carIndex >= 0 )
        {
            damageState = GetCharacterSheetManager()->GetCarDamageState( carIndex );
        }
    }

    if( damageState == eHusk )
    {
        m_previewImage->ScaleAboutCenter( HUSK_CORRECTION_SCALE );

        // show generic husk
        //
        m_previewImage->SetRawSprite( NULL, true );
    }
    else
    {
        // search for 2D image(s) in inventory
        //
        char name[ 16 ];

        if( damageState == eDamaged )
        {
            // show damaged vehicle
            //
#ifdef LOAD_DAMAGED_VEHICLE_IMAGES
            sprintf( name, "%sD.png", previewObject->nameModel );
            m_previewImage->ScaleAboutCenter( VEHICLE_DAMAGED_CORRECTION_SCALE );
#else
            sprintf( name, "%s.png", previewObject->nameModel );
            m_previewImage->ScaleAboutCenter( VEHICLE_CORRECTION_SCALE );
#endif
        }
        else
        {
            // show normal vehicle
            //
            sprintf( name, "%s.png", previewObject->nameModel );

            m_previewImage->ScaleAboutCenter( VEHICLE_CORRECTION_SCALE );
        }

        tSprite* pSprite = p3d::find<tSprite>( name );
        if( pSprite != NULL )
        {
            m_previewImage->SetRawSprite( pSprite, true );
        }
        else
        {
            rAssertMsg( false, "*** Can't find 2D vehicle image!!" );
        }
    }
}

const PreviewObject*
CGuiScreenPhoneBooth::GetCurrentPreviewObject() const
{
    const PreviewObject* previewObject = NULL;

    if( m_numPreviewVehicles > 0 )
    {
        previewObject = &m_previewVehicles[ m_currentPreviewVehicle ];
    }

    return previewObject;
}

void
CGuiScreenPhoneBooth::InitMenu()
{
    this->ClearShopVehicleRewards();

    const int highestLevelPlayed = GetCharacterSheetManager()->QueryHighestMission().mLevel;

    for( int i = 0; i <= highestLevelPlayed; i++ )
    {
        Reward* pReward = NULL;

        for( int j = (Reward::eBlank + 1); j < Reward::NUM_QUESTS; j++ )
        {
            pReward = GetRewardsManager()->GetReward( i, (Reward::eQuestType)j );
            if( pReward != NULL &&
                pReward->GetRewardType() == Reward::ALT_PLAYERCAR )
            {
                rAssert( m_numPreviewVehicles < MAX_NUM_PREVIEW_VEHICLES - 1 );
                m_numPreviewVehicles = this->InsertPreviewObject( m_previewVehicles,
                                                                  m_numPreviewVehicles,
                                                                  pReward,
                                                                  true );
            }
        }

        for( pReward = GetRewardsManager()->FindFirstMerchandise( i, Merchandise::SELLER_SIMPSON );
             pReward != NULL;
             pReward = GetRewardsManager()->FindNextMerchandise( i, Merchandise::SELLER_SIMPSON ) )
        {
            rAssert( m_numPreviewVehicles < MAX_NUM_PREVIEW_VEHICLES - 1 );
            m_numPreviewVehicles = this->InsertPreviewObject( m_previewVehicles,
                                                              m_numPreviewVehicles,
                                                              pReward,
                                                              true );
        }

        for( pReward = GetRewardsManager()->FindFirstMerchandise( i, Merchandise::SELLER_GIL );
             pReward != NULL;
             pReward = GetRewardsManager()->FindNextMerchandise( i, Merchandise::SELLER_GIL ) )
        {
            rAssert( m_numPreviewVehicles < MAX_NUM_PREVIEW_VEHICLES - 1 );
            m_numPreviewVehicles = this->InsertPreviewObject( m_previewVehicles,
                                                              m_numPreviewVehicles,
                                                              pReward,
                                                              true );
        }
    }

    rAssertMsg( m_numPreviewVehicles > 0, "No vehicle selections!" );

    // CustomShopSupport PhoneBooth overlay.
    //
    CustomShopSupportHack::PhoneBoothConfig shopConfig;
    const int currentLevel =
        static_cast< int >( GetGameplayManager()->GetCurrentLevelIndex() );
    const bool hasShopConfig =
        ModHackManager::GetActivePhoneBoothConfig( currentLevel, shopConfig );
    if( hasShopConfig )
    {
        // IncludedItems/Whitelist filters the base Reward Cars. Sale
        // merchandise (quest type eBlank) is left available. An empty list
        // removes all base Reward Cars, as documented by the launcher.
        if( shopConfig.hasIncludedItems )
        {
            int write = 0;
            for( int i = 0; i < m_numPreviewVehicles; ++i )
            {
                const PreviewObject& preview = m_previewVehicles[ i ];
                const bool isRewardCar =
                    preview.pReward != NULL &&
                    preview.pReward->GetRewardType() ==
                        Reward::ALT_PLAYERCAR &&
                    preview.pReward->GetQuestType() != Reward::eBlank;
                if( isRewardCar &&
                    FindPhoneShopItem( shopConfig.includedItems,
                                       preview.name ) == NULL )
                {
                    continue;
                }
                if( write != i )
                {
                    m_previewVehicles[ write ] = m_previewVehicles[ i ];
                }
                ++write;
            }
            m_numPreviewVehicles = write;
        }

        // FreeItems: add missing vehicles and unlock all of them.
        for( std::size_t i = 0; i < shopConfig.freeItems.size(); ++i )
        {
            const CustomShopSupportHack::ShopItem& item =
                shopConfig.freeItems[ i ];
            int index = FindPreviewVehicleIndex(
                m_previewVehicles, m_numPreviewVehicles, item.name.c_str() );
            if( index < 0 )
            {
                Reward* reward = FindBoundVehicleReward( item.name.c_str() );
                if( reward == NULL )
                {
                    const std::string path =
                        ModHackManager::GetPhoneBoothItemModelPath( item );
                    reward = CreateShopVehicleReward(
                        item.name.c_str(), currentLevel, path.c_str(), true );
                }
                if( reward == NULL )
                {
                    continue;
                }
                if( m_numPreviewVehicles >= MAX_NUM_PREVIEW_VEHICLES )
                {
                    rDebugPrintf( "PhoneBooth preview capacity reached; "
                                  "extra free vehicles ignored.\n" );
                    break;
                }
                m_numPreviewVehicles = InsertPreviewObject(
                    m_previewVehicles, m_numPreviewVehicles, reward, true );
                index = FindPreviewVehicleIndex(
                    m_previewVehicles, m_numPreviewVehicles, item.name.c_str() );
            }
            if( index >= 0 )
            {
                m_previewVehicles[ index ].isUnlocked = true;
                if( item.hasPath )
                {
                    const std::string path =
                        ModHackManager::GetPhoneBoothItemModelPath( item );
                    strncpy( m_previewVehicles[ index ].filename, path.c_str(),
                             sizeof( m_previewVehicles[ index ].filename ) );
                    m_previewVehicles[ index ].filename[
                        sizeof( m_previewVehicles[ index ].filename ) - 1 ] =
                        '\0';
                }
            }
        }

        // IncludedItems: keep whitelisted entries above and add missing ones.
        for( std::size_t i = 0; i < shopConfig.includedItems.size(); ++i )
        {
            const CustomShopSupportHack::ShopItem& item =
                shopConfig.includedItems[ i ];
            int index = FindPreviewVehicleIndex(
                m_previewVehicles, m_numPreviewVehicles, item.name.c_str() );
            if( index < 0 )
            {
                Reward* reward = FindBoundVehicleReward( item.name.c_str() );
                if( reward == NULL )
                {
                    const std::string path =
                        ModHackManager::GetPhoneBoothItemModelPath( item );
                    reward = CreateShopVehicleReward(
                        item.name.c_str(), currentLevel, path.c_str(), false );
                }
                if( reward == NULL )
                {
                    continue;
                }
                if( m_numPreviewVehicles >= MAX_NUM_PREVIEW_VEHICLES )
                {
                    rDebugPrintf( "PhoneBooth preview capacity reached; "
                                  "extra included vehicles ignored.\n" );
                    break;
                }
                m_numPreviewVehicles = InsertPreviewObject(
                    m_previewVehicles, m_numPreviewVehicles, reward, true );
                index = FindPreviewVehicleIndex(
                    m_previewVehicles, m_numPreviewVehicles, item.name.c_str() );
            }
            if( index >= 0 && item.hasPath )
            {
                const std::string path =
                    ModHackManager::GetPhoneBoothItemModelPath( item );
                strncpy( m_previewVehicles[ index ].filename, path.c_str(),
                         sizeof( m_previewVehicles[ index ].filename ) );
                m_previewVehicles[ index ].filename[
                    sizeof( m_previewVehicles[ index ].filename ) - 1 ] =
                    '\0';
            }
        }

        // ExcludedItems always wins, including over Free/Included entries.
        if( !shopConfig.excludedItems.empty() )
        {
            int write = 0;
            for( int i = 0; i < m_numPreviewVehicles; ++i )
            {
                if( !IsPhoneShopItemExcluded( shopConfig.excludedItems,
                                              m_previewVehicles[ i ].name ) )
                {
                    if( write != i )
                    {
                        m_previewVehicles[ write ] = m_previewVehicles[ i ];
                    }
                    ++write;
                }
            }
            m_numPreviewVehicles = write;
        }
    }

    // apply cheats, if enabled
    //
    if( GetCheatInputSystem()->IsCheatEnabled( CHEAT_ID_UNLOCK_VEHICLES ) )
    {
        for( int i = 0; i < m_numPreviewVehicles; i++ )
        {
            m_previewVehicles[ i ].isUnlocked = true;
        }
    }

    if( hasShopConfig && shopConfig.hideLocked )
    {
        int unlocked = 0;
        for( int i = 0; i < m_numPreviewVehicles; ++i )
        {
            if( m_previewVehicles[ i ].isUnlocked )
            {
                ++unlocked;
            }
        }
        // Documented safety: if no vehicle is unlocked, leave every vehicle
        // visible instead of producing an empty (crashing) phone booth list.
        if( unlocked > 0 )
        {
            int write = 0;
            for( int i = 0; i < m_numPreviewVehicles; ++i )
            {
                if( m_previewVehicles[ i ].isUnlocked )
                {
                    if( write != i )
                    {
                        m_previewVehicles[ write ] = m_previewVehicles[ i ];
                    }
                    ++write;
                }
            }
            m_numPreviewVehicles = write;
        }
    }

    rAssertMsg( m_numPreviewVehicles > 0, "No vehicle selections!" );
    if( m_currentPreviewVehicle < 0 ||
        m_currentPreviewVehicle >= m_numPreviewVehicles )
    {
        m_currentPreviewVehicle = 0;
    }
}

void CGuiScreenPhoneBooth::OnUpdate( unsigned int elapsedTime )
{
    IGuiScreenRewards::OnUpdate( elapsedTime );
}

void
CGuiScreenPhoneBooth::LoadSelectedReward()
{
    // unload 3D model first before loading reward
    //
    this->Unload3DModel();

    m_isLoading = true; // set loading flag
    m_isLoadingReward = true; // we're loading the selected reward

    const PreviewObject* currentPreviewObject = this->GetCurrentPreviewObject();

    VehicleCentral::DriverInit driverInit = VehicleCentral::ALLOW_DRIVER;
    ActionButton::SummonVehiclePhone::LoadVehicle( currentPreviewObject->name,
                                                   currentPreviewObject->filename,
                                                   driverInit );
}

void
CGuiScreenPhoneBooth::UpdateDamagedInfo()
{
    if( this->GetCurrentPreviewObject()->isUnlocked )
    {
        m_damagedInfo->SetVisible( true );

        HeapMgr()->PushHeap( GMA_LEVEL_HUD );

        Reward* pReward = this->GetCurrentPreviewObject()->pReward;
        rAssert( pReward != NULL );

        char buffer[ 16 ];

        int carIndex = GetCharacterSheetManager()->GetCarIndex( pReward->GetName() );
        if( carIndex != -1 )
        {
            float damagedAmount = 1.0f - GetCharacterSheetManager()->GetCarHealth( carIndex );
            if( damagedAmount >= 0.0f && damagedAmount <= 1.0f )
            {
                sprintf( buffer, "%.0f %%", damagedAmount * 100 );
                rAssert( m_vehicleDamaged != NULL );
                m_vehicleDamaged->SetString( 0, buffer );
            }
            else
            {
                rAssertMsg( false, "Why is the damage amount not between 0 and 1??" );
            }

            rAssert( m_repairCostInfo != NULL );
            m_repairCostInfo->SetVisible( damagedAmount == 1.0f );

            sprintf( buffer, "%d", GetShopRepairCost( pReward->GetName(),
                                                      pReward->GetRepairCost() ) );
            rAssert( m_vehicleRepairCost != NULL );
            m_vehicleRepairCost->SetString( 0, buffer );
        }
        else
        {
            // A custom/free vehicle may not have a persisted car-health slot;
            // simply hide the damaged panel instead of failing an assert.
            rDebugPrintf( "PhoneBooth: vehicle '%s' has no car index; "
                          "hiding damaged info.\n", pReward->GetName() );
            m_damagedInfo->SetVisible( false );
        }

        HeapMgr()->PopHeap( GMA_LEVEL_HUD );
    }
    else
    {
        m_damagedInfo->SetVisible( false );
    }
}

#ifdef SRR2_OVERRIDE_CAR_SELECTION

void
CGuiScreenPhoneBooth::HandleMessageForCar( eGuiMessage message, 
                                           unsigned int param1,
                                           unsigned int param2 )
{
    if( m_state == GUI_WINDOW_STATE_RUNNING )
    {
        switch( message )
        {
            case GUI_MSG_MENU_SELECTION_MADE:
            {
                rAssert( param1 == 0 );

                if( m_menuTeleport )
                {
                    if( s_currentTeleportSelection >= 0 &&
                        s_currentTeleportSelection < CharacterManager::GetNumTeleportDests() )
                    {
                        CharacterManager::Teleport(s_currentTeleportSelection );

                        m_pParent->HandleMessage( GUI_MSG_BACK_SCREEN );
                    }
                    else
                    {
                        rAssertMsg( 0, "WARNING: *** Invalid teleport destination selection!" );
                    }
                }
                else
                {
                    if( s_currentDebugVehicleSelection >= 0 &&
                        s_currentDebugVehicleSelection < static_cast<int>( NUM_OVERRIDE_VEHICLES ) )
                    {
                        char vehicleFileName[ 32 ];
                        sprintf( vehicleFileName, "%s%s.p3d",
                                 VEHICLES_DIR,
                                 OVERRIDE_VEHICLE_NAMES[ s_currentDebugVehicleSelection ] );

                        ActionButton::SummonVehiclePhone::CarSelectionInfo* pInfo =
                            ActionButton::SummonVehiclePhone::GetDebugCarSelectInfo();

                        rAssert( pInfo );
	                    pInfo->AddDebugVehicleSelectionInfo( vehicleFileName,
                                                             OVERRIDE_VEHICLE_NAMES[ s_currentDebugVehicleSelection ],
                                                             "" );

                        this->Unload3DModel(); // unload 3D model first

    	                ActionButton::SummonVehiclePhone::LoadDebugVehicle();

                        m_state = GUI_WINDOW_STATE_IDLE;
                    }
                    else
                    {
                        rAssertMsg( 0, "WARNING: *** Invalid vehicle selection!" );
                    }
                }

                break;
            }
            case GUI_MSG_MENU_SELECTION_VALUE_CHANGED:
            {
                rAssert( param1 == 0 );

                HeapMgr()->PushHeap( GMA_LEVEL_HUD );

                Scrooby::Text* vehicleNames = dynamic_cast<Scrooby::Text*>( m_pMenu->GetMenuItem( 0 )->GetItemValue() );
                rAssert( vehicleNames != NULL );

                if( m_menuTeleport )
                {
                    s_currentTeleportSelection = static_cast<int>( param2 );

                    if( s_currentTeleportSelection == 99 )
                    {
                        s_currentTeleportSelection = CharacterManager::GetNumTeleportDests() - 1;
                        m_pMenu->SetSelectionValue( 0, s_currentTeleportSelection);
                    }

                    if( s_currentTeleportSelection >= CharacterManager::GetNumTeleportDests() )
                    {
                        s_currentTeleportSelection = 0;
                        m_pMenu->SetSelectionValue( 0, s_currentTeleportSelection);
                    }

                    vehicleNames->SetString( s_currentTeleportSelection, CharacterManager::GetTeleportDest(s_currentTeleportSelection) );
                }
                else
                {
                    s_currentDebugVehicleSelection = static_cast<int>( param2 );

                    if( param2 < NUM_OVERRIDE_VEHICLES )
                    {
                        char textBibleEntry[ 16 ];
                        strcpy( textBibleEntry, OVERRIDE_VEHICLE_NAMES[ s_currentDebugVehicleSelection ] );
                        UnicodeChar* textBibleString = GetTextBibleString( SDL_strupr( textBibleEntry ) );
                        UnicodeString unicodeString;
                        if( textBibleString != NULL )
                        {
                            unicodeString.ReadUnicode( textBibleString );
                        }
                        else
                        {
                            unicodeString.ReadAscii( OVERRIDE_VEHICLE_NAMES[ s_currentDebugVehicleSelection ] );
                        }

                        vehicleNames->SetString( s_currentDebugVehicleSelection, unicodeString );
                    }
                }

                HeapMgr()->PopHeap( GMA_LEVEL_HUD );

                break;
            }
            default:
            {
                break;
            }
        }

        if( m_pMenu != NULL )
        {
            m_pMenu->HandleMessage( message, param1, param2 );
        }
    }

    CGuiScreen::HandleMessage( message, param1, param2 );
}

#endif

