#ifndef MODHACKS_FRAMELIMITERHACK_H
#define MODHACKS_FRAMELIMITERHACK_H

//=============================================================================
// Frame Limiter hack
//
// Built-in launcher hack (FrameLimiter), enabled by default. Paces the game
// loop to TargetFrameRate using a configurable sleep/busy-wait method.
//=============================================================================

class FrameLimiterHack
{
public:
    struct Settings
    {
        int targetFrameRate;
        bool limitWhileOnLoadingScreens;
        bool limitWhileOnMenus;
        int method; // 0 Waitable Timer(emulated), 1 Sleep, 2 Busy Wait, 3 Sleep+Busy
        int compensationLimitMs;
        bool highResolutionTimer;
        bool loadFilesWhileWaiting;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    // Sleeps until the target frame period measured from frameStartMicros
    // has elapsed, if pacing is enabled in the current context.
    static void Pace( unsigned int frameStartMicros,
                      bool isLoading, bool isMenu );
};

#endif // MODHACKS_FRAMELIMITERHACK_H
