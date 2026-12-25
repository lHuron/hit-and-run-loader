//=============================================================================
// Copyright (C) 2002 Radical Entertainment Ltd.  All rights reserved.
//
// File:        
//
// Description: Implement MissionCondition
//
// History:     09/07/2002 + Created -- NAME
//
//=============================================================================

//========================================
// System Includes
//========================================
// Foundation Tech
#include <raddebug.hpp>

//========================================
// Project Includes
//========================================

#include <mission/conditions/missioncondition.h>

#include <events/eventmanager.h>

#include <mission/gameplaymanager.h>
#include <worldsim/avatarmanager.h>
#include <worldsim/character/character.h>
#include <worldsim/redbrick/vehicle.h>
#include <meta/triggervolumetracker.h>

//******************************************************************************
//
// Global Data, Local Data, Local Classes
//
//******************************************************************************

bool MissionCondition::mFailedHitNRun = false;

//******************************************************************************
//
// Public Member Functions
//
//******************************************************************************

//==============================================================================
// MissionCondition::MissionCondition
//==============================================================================
// Description: Constructor.
//
// Parameters: None.
//
// Return:      N/A.
//
//==============================================================================
MissionCondition::MissionCondition() :
    mType( COND_INVALID ),
    mbIsViolated( false ),
    mLeaveInterior( false )
{
}

//==============================================================================
// MissionCondition::~MissionCondition
//==============================================================================
// Description: Destructor.
//
// Parameters: None.
//
// Return:      N/A.
//
//==============================================================================
MissionCondition::~MissionCondition()
{
}

//=============================================================================
// MissionCondition::Initialize
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      void 
//
//=============================================================================
void MissionCondition::Initialize()
{
    mbIsViolated = false;
    mLeaveInterior = false;

    mFailedHitNRun = false;
    //GetEventManager()->AddListener( this, EVENT_HIT_AND_RUN_CAUGHT );

    OnInitialize();
}

//=============================================================================
// MissionCondition::Finalize
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      void 
//
//=============================================================================
void MissionCondition::Finalize()
{
    //GetEventManager()->RemoveListener( this, EVENT_HIT_AND_RUN_CAUGHT );

    OnFinalize();

    mFailedHitNRun = false;
}

//=============================================================================
// MissionCondition::HandleEvent
//=============================================================================
// Description: Comment
//
// Parameters:  ( EventEnum id, void* pEventData )
//
// Return:      void 
//
//=============================================================================
void MissionCondition::HandleEvent( EventEnum id, void* pEventData )
{
    //if ( id == EVENT_HIT_AND_RUN_CAUGHT )
    //{
    //    mbIsViolated = true;
    //    mFailedHitNRun = true;
    //}
}

//=============================================================================
// MissionCondition::IsChaseCondition
//=============================================================================
// Description: Indicates whether this condition involves chasing.  Assume
//              false, and let those classes which have chases override this
//              function
//
// Parameters:  None
//
// Return:      Default value of false, to be overridden by chase conditions 
//
//=============================================================================
bool MissionCondition::IsChaseCondition()
{
    return( false );
}

//=============================================================================
// MissionCondition::IsClose
//=============================================================================
// Description: Indicates whether this condition is at all close to failure.
//              Very subjective, used for interactive music
//
// Parameters:  None
//
// Return:      True if close, false otherwise 
//
//=============================================================================
bool MissionCondition::IsClose()
{
    return( true );
}

//******************************************************************************
//
// Private Member Functions
//
//******************************************************************************

//=============================================================================
// OutsideTriggerCondition
//=============================================================================

OutsideTriggerCondition::OutsideTriggerCondition() :
    mDelayMs( 0 ),
    mOutsideMs( 0 )
{
    mTriggerName[ 0 ] = '\0';
    SetType( COND_OUTSIDE_TRIGGER );
}

OutsideTriggerCondition::~OutsideTriggerCondition()
{
}

void OutsideTriggerCondition::OnInitialize()
{
    mOutsideMs = 0;
}

void OutsideTriggerCondition::OnFinalize()
{
    mOutsideMs = 0;
}

void OutsideTriggerCondition::SetConditionDelay( unsigned int milliseconds )
{
    mDelayMs = milliseconds;
}

void OutsideTriggerCondition::SetConditionTrigger( const char* name )
{
    if( name == NULL )
    {
        mTriggerName[ 0 ] = '\0';
        return;
    }
    strncpy( mTriggerName, name, sizeof( mTriggerName ) - 1 );
    mTriggerName[ sizeof( mTriggerName ) - 1 ] = '\0';
}

void OutsideTriggerCondition::Update( unsigned int elapsedTime )
{
    if( IsViolated() || mTriggerName[ 0 ] == '\0' ||
        GetTriggerVolumeTracker() == NULL || GetAvatarManager() == NULL )
    {
        return;
    }

    TriggerVolume* volume =
        GetTriggerVolumeTracker()->GetTriggerByName( mTriggerName );
    Avatar* avatar = GetAvatarManager()->GetAvatarForPlayer( 0 );
    if( volume == NULL || avatar == NULL )
    {
        return;
    }

    rmt::Vector position;
    bool havePosition = false;
    if( avatar->IsInCar() && avatar->GetVehicle() != NULL )
    {
        avatar->GetVehicle()->GetPosition( &position );
        havePosition = true;
    }
    else if( avatar->GetCharacter() != NULL )
    {
        avatar->GetCharacter()->GetPosition( position );
        havePosition = true;
    }
    if( !havePosition )
    {
        return;
    }

    if( volume->Contains( position, 0.0f ) )
    {
        mOutsideMs = 0;
        return;
    }

    if( mDelayMs == 0 )
    {
        SetIsViolated( true );
        return;
    }

    mOutsideMs += elapsedTime;
    if( mOutsideMs >= mDelayMs )
    {
        SetIsViolated( true );
    }
}

//=============================================================================
// HitAndRunCaughtCondition
//=============================================================================

HitAndRunCaughtCondition::HitAndRunCaughtCondition() :
    mDelayMs( 0 ),
    mCaughtMs( 0 ),
    mbCaught( false )
{
    SetType( COND_HIT_AND_RUN_CAUGHT );
}

HitAndRunCaughtCondition::~HitAndRunCaughtCondition()
{
}

void HitAndRunCaughtCondition::OnInitialize()
{
    mbCaught = false;
    mCaughtMs = 0;
    GetEventManager()->AddListener( this, EVENT_HIT_AND_RUN_CAUGHT );
}

void HitAndRunCaughtCondition::OnFinalize()
{
    GetEventManager()->RemoveListener( this, EVENT_HIT_AND_RUN_CAUGHT );
    mbCaught = false;
    mCaughtMs = 0;
}

void HitAndRunCaughtCondition::SetConditionDelay( unsigned int milliseconds )
{
    mDelayMs = milliseconds;
}

void HitAndRunCaughtCondition::HandleEvent( EventEnum id, void* pEventData )
{
    if( id == EVENT_HIT_AND_RUN_CAUGHT )
    {
        mbCaught = true;
        mCaughtMs = 0;
    }
    MissionCondition::HandleEvent( id, pEventData );
}

void HitAndRunCaughtCondition::Update( unsigned int elapsedTime )
{
    if( IsViolated() || !mbCaught )
    {
        return;
    }
    if( mDelayMs == 0 )
    {
        SetIsViolated( true );
        return;
    }
    mCaughtMs += elapsedTime;
    if( mCaughtMs >= mDelayMs )
    {
        SetIsViolated( true );
    }
}
