#ifndef MODHACKS_CUSTOMANIMATIONSETSUPPORTHACK_H
#define MODHACKS_CUSTOMANIMATIONSETSUPPORTHACK_H

//=============================================================================
// CustomAnimationSetSupport.
//
// When requested by an enabled mod, clothes shops use the animation set
// passed to AddPCCharacter/AddCharacter when the player was created instead
// of the per-level hard-coded character animation set.
//=============================================================================

class CustomAnimationSetSupportHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_CUSTOMANIMATIONSETSUPPORTHACK_H
