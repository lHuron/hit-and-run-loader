#ifndef MODHACKS_CUSTOMSKINPREVIEWANIMATIONSHACK_H
#define MODHACKS_CUSTOMSKINPREVIEWANIMATIONSHACK_H

//=============================================================================
// CustomSkinPreviewAnimations.
//
// Reads CustomSkinPreviewAnimations.ini:
//   [Miscellaneous]
//   0=brt_loco_idle_rest
//   ...
// Level keys are 0-based gameplay level indexes (0..6). Missing entries keep
// the game's hard-coded animation names.
//=============================================================================

#include <string>

class CustomSkinPreviewAnimationsHack
{
public:
    // Returns the configured animation name for the level, or `fallback`
    // (the original hard-coded name) when the hack or entry is absent.
    static std::string GetPreviewAnimationName( int levelIndex,
                                                const char* fallback );
};

#endif // MODHACKS_CUSTOMSKINPREVIEWANIMATIONSHACK_H
