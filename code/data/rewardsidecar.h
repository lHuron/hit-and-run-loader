#ifndef REWARDSIDECAR_H
#define REWARDSIDECAR_H

//=============================================================================
// RewardSidecar - bridge between the game save flow and the loader's
// .mmlext sidecar.
//
// Keeps IncreasedRewardLimits purchases (stable IDs) outside the original
// CharacterSheet, so the save format and its size stay untouched. Every call
// is fail-safe: a missing/corrupt sidecar never blocks loading or saving the
// base save.
//=============================================================================

struct SaveGameInfoData;

namespace RewardSidecar
{
    // Loads the sidecar for `slot` using the already loaded save metadata and
    // marks matching current merchandise as purchased for the next rewards
    // synchronization.
    void OnLoadComplete( unsigned int slot, const SaveGameInfoData* info );

    // Writes/merges the sidecar after a successful base save.
    void OnSaveComplete( unsigned int slot, const SaveGameInfoData* info );

    // Removes sidecar files when the base save is deleted.
    void OnDeleteGame( const char* fileName );

    // Drops the in-session previous-identity cache for new games.
    void OnResetGame();
}

#endif // REWARDSIDECAR_H
