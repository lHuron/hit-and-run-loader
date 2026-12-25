#ifndef MODHACKS_CUSTOMAUDIOSUPPORTHACK_H
#define MODHACKS_CUSTOMAUDIOSUPPORTHACK_H

//=============================================================================
// Custom Audio Support hack (CustomAudioSupport.xml)
//=============================================================================

class CustomAudioSupportHack
{
public:
    static int GetMusicSamplingRate( int fallback );
    static int GetInteriorMusicEventIndex( const char* interiorName,
                                           int fallbackIndex );
    static int GetStartAmbienceEventIndex( int levelNumber, int missionIndex,
                                           int fallbackEvent );
};

#endif // MODHACKS_CUSTOMAUDIOSUPPORTHACK_H
