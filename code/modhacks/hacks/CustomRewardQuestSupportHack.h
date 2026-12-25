#ifndef MODHACKS_CUSTOMREWARDQUESTSUPPORT_H
#define MODHACKS_CUSTOMREWARDQUESTSUPPORT_H

//=============================================================================
// CustomRewardQuestSupport.
//
// Reads CustomRewardQuestSupport.ini ([ShowQuestComplete]) and keeps the
// per-level busted counter in CustomSaveData. Reward binding for the new
// quest types (wasps, busted, ...) lives in RewardsManager; this class owns
// the config and the save-backed counters shared by the engine hooks.
//=============================================================================

class CustomRewardQuestSupportHack
{
public:
    // True when an enabled mod requests CustomRewardQuestSupport.
    static bool IsEnabled();

    // [ShowQuestComplete] <Quest>=1 flags. Case-insensitive quest name.
    static bool ShouldShowQuestComplete( const char* questName );

    // Per-level Busted counter (0-based level index), backed by CustomSaveData.
    static int GetBustedCount( int levelIndex );
    static void IncrementBusted( int levelIndex );
};

#endif // MODHACKS_CUSTOMREWARDQUESTSUPPORT_H
