#ifndef MODHACKS_CUSTOMBONUSMISSIONSUPPORTHACK_H
#define MODHACKS_CUSTOMBONUSMISSIONSUPPORTHACK_H

//=============================================================================
// Custom Bonus Mission Support hack
//
// Parses CustomBonusMissionSupport.ini:
//   [StreetRaceIntroDialogueMissionIndex]
//   mhouse=9
// Maps a street-race character name to the mission index used for its intro
// dialogue (the base game hardcodes Milhouse=9, Nelson=10, Ralph=11).
//=============================================================================

#include <p3d/p3dtypes.hpp>

class CustomBonusMissionSupportHack
{
public:
    static bool GetStreetRaceIntroMissionIndex( tUID characterUID,
                                                int& missionIndex );
};

#endif // MODHACKS_CUSTOMBONUSMISSIONSUPPORTHACK_H
