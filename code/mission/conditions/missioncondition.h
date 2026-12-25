//=============================================================================
// Copyright (C) 2002 Radical Entertainment Ltd.  All rights reserved.
//
// File:        missioncondition.h
//
// Description: Blahblahblah
//
// History:     09/07/2002 + Created -- NAME
//
//=============================================================================

#ifndef MISSIONCONDITION_H
#define MISSIONCONDITION_H

//========================================
// Nested Includes
//========================================

#include <events/eventlistener.h>

//========================================
// Forward References
//========================================

//=============================================================================
//
// Synopsis:    Blahblahblah
//
//=============================================================================

namespace MissionConditionNames
{
    const char* const Name[] = 
    {
        "invalid",
        "damage",
        "playerhit",
        "timeout",
        "outofvehicle",
        "followdistance",
        "outofbounds",
        "race",
        "leaveinterior",
        "position",
        "carryingspcollectible",
        "notabducted",
        "hitandruncought",
        "keepbarrel",
        "getcollectibles",
        "outsidetrigger"
    };

}

class MissionCondition : public EventListener
{
public:
    MissionCondition();
    virtual ~MissionCondition();

    enum ConditionTypeEnum
    {
        COND_INVALID,
	    COND_VEHICLE_DAMAGE,
	    COND_PLAYER_HIT,
	    COND_TIME_OUT,
	    COND_PLAYER_OUT_OF_VEHICLE,
        COND_FOLLOW_DISTANCE,
	    COND_OUT_OF_BOUNDS,
        COND_RACE,
        COND_LEAVE_INTERIOR,
        COND_POSITION,
        COND_CARRYING_STATEPROP_COLLECTIBLE,
        COND_NOT_ABDUCTED,
        COND_HIT_AND_RUN_CAUGHT,
        COND_KEEP_BARREL,
        COND_GET_COLLECTIBLES,
        COND_OUTSIDE_TRIGGER,
	    NUM_CONDITIONS
    };

	ConditionTypeEnum GetType() const;

    // Index in the text bible of the description for this condition
	//unsigned int GetDescriptionIndex();
    // Index in the text bible of the message when this condition fails
	//unsigned int GetFailMessageIndex();

    void Initialize();
    void Finalize();

    // Returns true if this condition has been violated
    bool IsViolated();
    bool LeaveInterior();

    // the Mission Stage should call this every frame
    virtual void Update( unsigned int elapsedTime ) {};

    virtual void HandleEvent( EventEnum id, void* pEventData );

    virtual bool IsChaseCondition();
    virtual bool IsClose();
    void SetIsViolated( bool bIsViolated );

    // AdditionalScriptFunctionality tuning hooks (SetCondDelay/SetCondTrigger).
    virtual void SetConditionDelay( unsigned int milliseconds ) { (void)milliseconds; }
    virtual void SetConditionTrigger( const char* name ) { (void)name; }

protected:
    virtual void OnInitialize() {};
    virtual void OnFinalize() {};

   	void SetType( ConditionTypeEnum type );
    
    void SetLeaveInterior( bool bIsLeaving );

    ConditionTypeEnum mType;

private:
    //Prevent wasteful constructor creation.
    MissionCondition( const MissionCondition& missioncondition );
    MissionCondition& operator=( const MissionCondition& missioncondition );

    bool mbIsViolated;
    bool mLeaveInterior;

    static bool mFailedHitNRun;  //Shared among all the conditions.
};


//=============================================================================
// MissionCondition::GetType
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      inline 
//
//=============================================================================
inline MissionCondition::ConditionTypeEnum
MissionCondition::GetType() const
{
    if ( mFailedHitNRun )
    {
        return COND_HIT_AND_RUN_CAUGHT;
    }

    return mType;
}

//=============================================================================
// MissionCondition::GetType
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      inline 
//
//=============================================================================
inline void
MissionCondition::SetType( MissionCondition::ConditionTypeEnum type )
{
    mType = type;
}

// Fails once the player leaves the named trigger volume. Configured by
// AddCondition("outsidetrigger") + SetCondTrigger(name); SetCondDelay adds a
// grace period in milliseconds after leaving the volume.
class OutsideTriggerCondition : public MissionCondition
{
public:
    OutsideTriggerCondition();
    virtual ~OutsideTriggerCondition();

    virtual void Update( unsigned int elapsedTime );
    virtual void SetConditionDelay( unsigned int milliseconds );
    virtual void SetConditionTrigger( const char* name );

protected:
    virtual void OnInitialize();
    virtual void OnFinalize();

private:
    char mTriggerName[ 64 ];
    unsigned int mDelayMs;
    unsigned int mOutsideMs;
};

// Fails after EVENT_HIT_AND_RUN_CAUGHT (optionally after SetCondDelay).
class HitAndRunCaughtCondition : public MissionCondition
{
public:
    HitAndRunCaughtCondition();
    virtual ~HitAndRunCaughtCondition();

    virtual void Update( unsigned int elapsedTime );
    virtual void SetConditionDelay( unsigned int milliseconds );
    virtual void HandleEvent( EventEnum id, void* pEventData );

protected:
    virtual void OnInitialize();
    virtual void OnFinalize();

private:
    unsigned int mDelayMs;
    unsigned int mCaughtMs;
    bool mbCaught;
};

// Minimal condition used for AdditionalScriptFunctionality condition types
// whose original behaviour is not reconstructed yet. It parses/loads without
// failing validation and never trips.
class PassiveMissionCondition : public MissionCondition
{
public:
    explicit PassiveMissionCondition( ConditionTypeEnum type )
    {
        SetType( type );
    }
};

//=============================================================================
// MissionCondition::IsViolated
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      inline 
//
//=============================================================================
inline bool MissionCondition::IsViolated()
{
    return mbIsViolated;
}

//=============================================================================
// MissionCondition::LeaveInterior
//=============================================================================
// Description: Comment
//
// Parameters:  ()
//
// Return:      bool 
//
//=============================================================================
inline bool MissionCondition::LeaveInterior()
{
    return mLeaveInterior;
}

//=============================================================================
// MissionCondition::SetIsViolated
//=============================================================================
// Description: Comment
//
// Parameters:  ( bool bIsViolated )
//
// Return:      inline 
//
//=============================================================================
inline void MissionCondition::SetIsViolated( bool bIsViolated )
{
    mbIsViolated = bIsViolated;
}

//=============================================================================
// MissionCondition::SetLeaveInterior
//=============================================================================
// Description: Comment
//
// Parameters:  ( bool bIsLeaving )
//
// Return:      void 
//
//=============================================================================
inline void MissionCondition::SetLeaveInterior( bool bIsLeaving )
{
    mLeaveInterior = bIsLeaving;
}
 
#endif //MISSIONCONDITION_H
