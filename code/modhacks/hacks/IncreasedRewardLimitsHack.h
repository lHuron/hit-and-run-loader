#ifndef MODHACKS_INCREASEDREWARDLIMITSHACK_H
#define MODHACKS_INCREASEDREWARDLIMITSHACK_H

//=============================================================================
// Increased Reward Limits hack
//
// Activated by RequiredHack=IncreasedRewardLimits. When a mod enables it:
//   - RewardsManager accepts more than 8 merchandise entries per level
//     (and more than 3 interior skins), growing its inventory dynamically.
//   - The phone-booth clothing preview uses IncreasedRewardLimits.ini's
//     [Previews] SkinLimit (default 200 when the file is absent).
//   - Purchases past the 12 persisted CharacterSheet slots are kept in
//     memory for the current session (see CharacterSheetManager).
// Without the hack the original limits and fallbacks are unchanged.
//=============================================================================

class IncreasedRewardLimitsHack
{
public:
    static bool IsEnabled();
    // Returns `fallback` (4, the original clothing preview capacity) when the
    // hack is not requested. With the hack, returns the clamped SkinLimit.
    static int GetPreviewSkinLimit( int fallback );
};

#endif // MODHACKS_INCREASEDREWARDLIMITSHACK_H
