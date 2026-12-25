#ifndef MODHACKS_CUSTOMMISSIONSKIPFAILCOUNTSHACK_H
#define MODHACKS_CUSTOMMISSIONSKIPFAILCOUNTSHACK_H

//=============================================================================
// CustomMissionSkipFailCounts.
//
// Reads CustomMissionSkipFailCounts.ini:
//   [Miscellaneous]
//   FailCount=7            ; optional global default
//   FailCountL1=7          ; per-level default (1-based level)
//   FailCountL1M2=9        ; per-mission override
//   FailCountL1M0=-1       ; negative disables skipping
//=============================================================================

class CustomMissionSkipFailCountsHack
{
public:
    // Returns the number of failed attempts required before Mission Over
    // offers Skip, or a negative value when skipping is disabled. `fallback`
    // is the original hard-coded threshold. Levels are 0-based gameplay level
    // indexes; missions are 0-based RenderEnums::MissionEnum values.
    static int GetSkipFailCount( int levelIndex, int missionIndex,
                                 int fallback );
};

#endif // MODHACKS_CUSTOMMISSIONSKIPFAILCOUNTSHACK_H
