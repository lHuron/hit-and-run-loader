#include <modhacks/hacks/CustomHeadlightsHack.h>

#include <MobileModLoader.h>

namespace
{
    const int kLevelCount = 7;
    // The launcher hack numbers levels from 8 (L1) to 14 (L7). The mapping
    // matches the base game's per-level headlight scales.
    const int kLevelKeyOffset = 8;
    // Scales are brightness multipliers; the base game stays below 1.
    const float kMaxScale = 4.0f;

    struct LightScales
    {
        float headlights[ kLevelCount ];
        float taillights[ kLevelCount ];
    };

    LightScales LoadScales()
    {
        LightScales scales;
        for( int i = 0; i < kLevelCount; ++i )
        {
            scales.headlights[ i ] = -1.0f;
            scales.taillights[ i ] = -1.0f;

            float value = 0.0f;
            if( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", i,
                                                      kLevelKeyOffset, 0.0f,
                                                      kMaxScale, value ) )
            {
                scales.headlights[ i ] = value;
            }
            if( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomTaillights", i,
                                                      kLevelKeyOffset, 0.0f,
                                                      kMaxScale, value ) )
            {
                scales.taillights[ i ] = value;
            }
        }
        return scales;
    }

    // Thread-safe lazy initialization (C++11): vehicles can be loaded from
    // more than one thread.
    const LightScales& GetScales()
    {
        static const LightScales scales = LoadScales();
        return scales;
    }
}

float CustomHeadlightsHack::GetHeadlightScale( int levelIndex )
{
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return -1.0f;
    }
    return GetScales().headlights[ levelIndex ];
}

float CustomHeadlightsHack::GetTaillightScale( int levelIndex )
{
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return -1.0f;
    }
    return GetScales().taillights[ levelIndex ];
}
