#ifndef REWARDLIMITS_H
#define REWARDLIMITS_H

//
// Capacities shared by the reward registration and its UI consumers.
//
// AddMerchandise refuses interior merchandise beyond MAX_INTERIOR_MERCHANDISE
// so the skin gallery (3 slots) and the clothing preview (4 slots, including
// the default skin) can never be written past their fixed arrays.
//
namespace RewardLimits
{
    const int MAX_INTERIOR_MERCHANDISE = 3; // guiscreenskingallery slots
    const int MAX_GALLERY_SELECTIONS = 3;    // guiscreenskingallery
    const int MAX_CLOTHING_PREVIEWS = 4;     // guiscreenrewards m_previewClothing
    const int MAX_TOKEN_STORE = 8;           // rewardsmanager MAX_INVENTORY
}

#endif // REWARDLIMITS_H
