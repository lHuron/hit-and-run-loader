#ifndef MODHACKS_INCREASEDVIDEORESOLUTIONSUPPORTHACK_H
#define MODHACKS_INCREASEDVIDEORESOLUTIONSUPPORTHACK_H

//=============================================================================
// IncreasedVideoResolutionSupport (legacy alias CustomVideoResolutionSupport).
//
// Raises the movie render strategy's segment limits from the default single
// 1024x1024 tile (FFmpeg) or 256x256 / 9 tiles (Bink) to 2048x1024 segments
// with up to 9 tiles (about 6144x3072), matching the launcher hack.
//=============================================================================

class IncreasedVideoResolutionSupportHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_INCREASEDVIDEORESOLUTIONSUPPORTHACK_H
