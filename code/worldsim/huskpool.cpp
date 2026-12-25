//=============================================================================
// Copyright (C) 2003 Radical Entertainment Ltd.  All rights reserved.
//
// File:        huskpool.cpp
//
// Description: 
//
// History:     Mar 27, 2003 - created, gmayer
//
//=============================================================================


#include <worldsim/vehiclecentral.h>
#include <worldsim/redbrick/geometryvehicle.h>
#include <worldsim/redbrick/vehicle.h>
#include <worldsim/huskpool.h>
#include <worldsim/redbrick/trafficlocomotion.h>

#include <memory/srrmemory.h>

#include <mission/gameplaymanager.h>
#include <modhacks/ModHackManager.h>
#include <p3d/utility.hpp>
#include <loading/loadingmanager.h>
#include <loading/filehandlerenum.h>


//=============================================================================
// HuskPool::HuskPool
//=============================================================================
// Description: Comment
//
// Parameters:  (int num)
//
// Return:      HuskPool
//
//=============================================================================
HuskPool::HuskPool()
{
    mTotalNum = 0;
    mHuskArray = NULL;
    mPreparingCustomHusk = false;
    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        mCustomHusks[ i ].originalVehicle = NULL;
        mCustomHusks[ i ].huskVehicle = NULL;
        mCustomHusks[ i ].huskName[ 0 ] = '\0';
        mCustomHusks[ i ].inUse = false;
        mCustomHusks[ i ].ready = false;
    }
}


//=============================================================================
// ::~HuskPool
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      HuskPool
//
//=============================================================================
HuskPool::~HuskPool()
{

}


//=============================================================================
// HuskPool::Init
//=============================================================================
// Description: Comment
//
//      this has to be called from GameplayContext and DemoContext OnStart

//
// Parameters:  (int num)
//
// Return:      void 
//
//=============================================================================
void HuskPool::Init(int num)
{

MEMTRACK_PUSH_GROUP( "HuskPool Init" );

    GameMemoryAllocator gma = GetGameplayManager()->GetCurrentMissionHeap();    
    HeapMgr()->PushHeap (gma);

    mTotalNum = num;

    mHuskArray = new HuskData[num];
    
    for( int i=0; i<num; i++)
    {
        // initially make all husks VT_TRAFFIC
        // set the husk type to whatever the vehicle that just got destroyed is...
    
        Vehicle* huskVehicle = GetVehicleCentral()->InitVehicle("huskA", false, 0, VT_TRAFFIC);
        rAssert( huskVehicle );

        huskVehicle->AddRef();
        huskVehicle->SetLocomotion( VL_PHYSICS );
#ifdef DEBUGWATCH
        // HACK:
        // Automatically take it out of vehicleAIRender, so we don't 
        // clutter up the render slots
        huskVehicle->mTrafficLocomotion->GetAI()->UnregisterAI();
#endif

        mHuskArray[i].huskVehicle = huskVehicle;
        mHuskArray[i].originalVehicle = NULL;
        mHuskArray[i].inUse = false;    
    }    
    HeapMgr()->PopHeap (gma);

MEMTRACK_PUSH_GROUP( "HuskPool Init" );
   
}


//=============================================================================
// HuskPool::Empty
//=============================================================================
// Description: Comment
//
//
//  called from PauseContext and DemoContext OnStop
//
// Parameters:  ()
//
// Return:      void 
//
//=============================================================================
void HuskPool::Empty()
{
    // called when you're leaving the level
    int i;
    for(i = 0; i < mTotalNum; i++)
    {
        // TODO:
        // Should do this just in case?
        //GetVehicleCentral()->RemoveVehicleFromActiveList( mHuskArray[i].huskVehicle );

        mHuskArray[i].huskVehicle->ReleaseVerified();    
        mHuskArray[i].huskVehicle = NULL;

        if( mHuskArray[i].originalVehicle )
        {
            mHuskArray[i].originalVehicle->Release();
            mHuskArray[i].originalVehicle = NULL;
        }
    }
    
    for( i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( mCustomHusks[ i ].originalVehicle != NULL )
        {
            mCustomHusks[ i ].originalVehicle->Release();
        }
        if( mCustomHusks[ i ].huskVehicle != NULL )
        {
            mCustomHusks[ i ].huskVehicle->Release();
        }
        mCustomHusks[ i ].originalVehicle = NULL;
        mCustomHusks[ i ].huskVehicle = NULL;
        mCustomHusks[ i ].huskName[ 0 ] = '\0';
        mCustomHusks[ i ].inUse = false;
        mCustomHusks[ i ].ready = false;
    }

    mTotalNum = 0;
    delete[] mHuskArray;
    mHuskArray = NULL;
}


namespace
{
    bool HuskNameEquals( const char* a, const char* b )
    {
        if( a == NULL || b == NULL )
        {
            return false;
        }
        while( *a != '\0' && *b != '\0' )
        {
            char ca = *a++;
            char cb = *b++;
            if( ca >= 'A' && ca <= 'Z' )
            {
                ca = static_cast< char >( ca - 'A' + 'a' );
            }
            if( cb >= 'A' && cb <= 'Z' )
            {
                cb = static_cast< char >( cb - 'A' + 'a' );
            }
            if( ca != cb )
            {
                return false;
            }
        }
        return *a == '\0' && *b == '\0';
    }
}

void HuskPool::PrepareCustomHuskFor( Vehicle* originalVehicle )
{
    if( originalVehicle == NULL || mPreparingCustomHusk )
    {
        return;
    }

    std::string huskName;
    if( !ModHackManager::GetCarHuskName( originalVehicle->GetName(),
                                         huskName ) ||
        huskName.empty() ||
        HuskNameEquals( huskName.c_str(), originalVehicle->GetName() ) )
    {
        return;
    }

    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( mCustomHusks[ i ].ready &&
            HuskNameEquals( mCustomHusks[ i ].huskName, huskName.c_str() ) )
        {
            return;
        }
    }

    int slot = -1;
    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( !mCustomHusks[ i ].ready )
        {
            slot = i;
            break;
        }
    }
    if( slot < 0 )
    {
        return;
    }

    tCompositeDrawable* art =
        p3d::find< tCompositeDrawable >( huskName.c_str() );
    if( art == NULL )
    {
        char huskFile[ 160 ];
        snprintf( huskFile, sizeof( huskFile ), "art\\cars\\%s.p3d",
                  huskName.c_str() );
        GetLoadingManager()->LoadSync( FILEHANDLER_PURE3D, huskFile,
                                       GMA_LEVEL_MISSION );
        art = p3d::find< tCompositeDrawable >( huskName.c_str() );
    }
    if( art == NULL )
    {
        // Let RequestHusk fall back to the shared husk pool.
        return;
    }

    mPreparingCustomHusk = true;
    Vehicle* husk = GetVehicleCentral()->InitVehicle(
        huskName.c_str(), false, 0, VT_TRAFFIC );
    mPreparingCustomHusk = false;
    if( husk == NULL )
    {
        return;
    }

    husk->AddRef(); // pool owns the reusable custom husk vehicle
    husk->SetLocomotion( VL_PHYSICS );
#ifdef DEBUGWATCH
    if( husk->mTrafficLocomotion && husk->mTrafficLocomotion->GetAI() )
    {
        husk->mTrafficLocomotion->GetAI()->UnregisterAI();
    }
#endif

    mCustomHusks[ slot ].originalVehicle = NULL;
    mCustomHusks[ slot ].huskVehicle = husk;
    const std::size_t length = huskName.size() <
        sizeof( mCustomHusks[ slot ].huskName ) - 1
        ? huskName.size() : sizeof( mCustomHusks[ slot ].huskName ) - 1;
    for( std::size_t c = 0; c < length; ++c )
    {
        mCustomHusks[ slot ].huskName[ c ] = huskName[ c ];
    }
    mCustomHusks[ slot ].huskName[ length ] = '\0';
    mCustomHusks[ slot ].inUse = false;
    mCustomHusks[ slot ].ready = true;
}

//=============================================================================
// HuskPool::RequestHusk
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      Vehicle
//
//=============================================================================
Vehicle* HuskPool::RequestHusk( VehicleType vt, Vehicle* originalVehicle )
{
    rAssert( originalVehicle );
    if( originalVehicle == NULL )
    {
        return NULL;
    }

    if( !WillMakeConvincingHusk( originalVehicle ) )
    {
        return NULL;
    }

    std::string customHuskName;
    if( ModHackManager::GetCarHuskName( originalVehicle->GetName(),
                                        customHuskName ) &&
        !customHuskName.empty() )
    {
        // Use the vehicle prepared by PrepareCustomHuskFor. If it is not
        // ready (or is already in use), fall through to the shared husk pool;
        // never create vehicles or load assets from a destruction event.
        for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
        {
            if( mCustomHusks[ i ].ready &&
                !mCustomHusks[ i ].inUse &&
                HuskNameEquals( mCustomHusks[ i ].huskName,
                                customHuskName.c_str() ) )
            {
                mCustomHusks[ i ].inUse = true;
                mCustomHusks[ i ].huskVehicle->mVehicleType = vt;
                mCustomHusks[ i ].huskVehicle->mGeometryVehicle->SetFadeAlpha( 255 );
                rAssert( mCustomHusks[ i ].originalVehicle == NULL );
                mCustomHusks[ i ].originalVehicle = originalVehicle;
                mCustomHusks[ i ].originalVehicle->AddRef();
                return mCustomHusks[ i ].huskVehicle;
            }
        }
    }

    for( int i = 0; i < mTotalNum; i++ )
    {
        if(mHuskArray[i].inUse == false)
        {
            // give 'em this one
            mHuskArray[i].inUse = true;
            mHuskArray[i].huskVehicle->mVehicleType = vt;   // I'm pretty sure this is safe to set on the fly
            mHuskArray[i].huskVehicle->mGeometryVehicle->SetFadeAlpha( 255 ); // restore vehicle fade alpha

            // store away the original vehicle
            rAssert( mHuskArray[i].originalVehicle == NULL );
            mHuskArray[i].originalVehicle = originalVehicle;
            mHuskArray[i].originalVehicle->AddRef();

            return mHuskArray[i].huskVehicle;            
        }
    }

    //rReleaseAssertMsg(0, "Not enough husks to go around!");
    return NULL;
}


//=============================================================================
// HuskPool::FreeHusk
//=============================================================================
// Description: Comment
//
// Parameters:  (Vehicle* husk)
//
// Return:      void 
//
//=============================================================================
void HuskPool::FreeHusk(Vehicle* husk)
{
    if( husk == NULL )
    {
        return;
    }

    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( mCustomHusks[ i ].huskVehicle == husk &&
            mCustomHusks[ i ].inUse )
        {
            mCustomHusks[ i ].inUse = false;
            if( mCustomHusks[ i ].originalVehicle != NULL )
            {
                mCustomHusks[ i ].originalVehicle->Release();
                mCustomHusks[ i ].originalVehicle = NULL;
            }
            // Keep the prepared husk vehicle alive in the pool for reuse;
            // Empty() releases it when leaving the level.
            return;
        }
    }

    for( int i = 0; i < mTotalNum; i++)
    {
        if( mHuskArray[i].huskVehicle == husk &&
			mHuskArray[i].inUse )
        {
            mHuskArray[i].inUse = false;

            rAssert( mHuskArray[i].originalVehicle );
            mHuskArray[i].originalVehicle->Release();
            mHuskArray[i].originalVehicle = NULL;

            return;
        }
    }
}

bool HuskPool::IsHuskType( VehicleEnum::VehicleID id )
{   
    // NOTE:
    // If we start using other Husk models other than "huskA", 
    // we add the ID checks here...
    if( id == VehicleEnum::HUSKA )
    {
        return true;
    }
    return ModHackManager::IsCustomHuskIndex( static_cast< int >( id ) );
}


Vehicle* HuskPool::FindOriginalVehicleGivenHusk( Vehicle* husk )
{
    if( husk == NULL )
    {
        return NULL;
    }

    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( mCustomHusks[ i ].inUse && mCustomHusks[ i ].huskVehicle == husk )
        {
            return mCustomHusks[ i ].originalVehicle;
        }
    }

    for( int i = 0; i < mTotalNum; i++)
    {
        if(mHuskArray[i].huskVehicle == husk)
        {
            rAssert( mHuskArray[i].inUse );
            rAssert( mHuskArray[i].originalVehicle );
            return mHuskArray[i].originalVehicle;
        }
    }

    return NULL;
}

Vehicle* HuskPool::FindHuskGivenOriginalVehicle( Vehicle* v )
{
    if( v == NULL )
    {
        return NULL;
    }

    for( int i = 0; i < MAX_CUSTOM_HUSKS; ++i )
    {
        if( mCustomHusks[ i ].inUse &&
            mCustomHusks[ i ].originalVehicle == v )
        {
            return mCustomHusks[ i ].huskVehicle;
        }
    }

    for( int i = 0; i < mTotalNum; i++)
    {
        if(mHuskArray[i].originalVehicle == v)
        {
            rAssert( mHuskArray[i].inUse );
            rAssert( mHuskArray[i].huskVehicle );
            return mHuskArray[i].huskVehicle;
        }
    }

    return NULL;

}


bool HuskPool::WillMakeConvincingHusk( Vehicle* origV )
{
    if( ModHackManager::IsNoHuskCar( origV->GetName() ) )
    {
        return false;
    }

    std::string customHuskName;
    if( ModHackManager::GetCarHuskName( origV->GetName(), customHuskName ) &&
        !customHuskName.empty() )
    {
        // A per-car husk model (CustomCarSupport Husk=) is convincing even
        // for cars that normally blow up without leaving HuskA behind.
        return true;
    }

    // these cars don't look anything remotely like 
    // HuskA, so we blow them up and leave nothing behind

    if( origV->mVehicleID == VehicleEnum::HONOR_V || 
        origV->mVehicleID == VehicleEnum::SCHOOLBU || 
        origV->mVehicleID == VehicleEnum::WILLI_V || 
        origV->mVehicleID == VehicleEnum::HALLO   || 
        origV->mVehicleID == VehicleEnum::OBLIT_V || 

        origV->mVehicleID == VehicleEnum::MONO_V  || 
        origV->mVehicleID == VehicleEnum::KNIGH_V || 
        origV->mVehicleID == VehicleEnum::CFIRE_V || 
        origV->mVehicleID == VehicleEnum::CCOLA   || 
        origV->mVehicleID == VehicleEnum::HBIKE_V || 

        origV->mVehicleID == VehicleEnum::ROCKE_V || 
        origV->mVehicleID == VehicleEnum::ATV_V   || 
        origV->mVehicleID == VehicleEnum::DUNE_V  || 
        origV->mVehicleID == VehicleEnum::COFFIN  || 
        origV->mVehicleID == VehicleEnum::SHIP    || 

        origV->mVehicleID == VehicleEnum::WITCHCAR )
    {
        return false;
    }
    return true;
}