#ifndef MODHACKS_DRUNKCAMERAHACK_H
#define MODHACKS_DRUNKCAMERAHACK_H

//=============================================================================
// Drunk Camera hack
//
// Built-in launcher hack (DrunkCamera). Applies a smooth roll wobble between
// MinDegrees and MaxDegrees (read from [HackOptions]) to the active camera.
//=============================================================================

class DrunkCameraHack
{
public:
    struct Settings
    {
        float minDegrees;
        float maxDegrees;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    // Advances the wobble timer and returns the current roll offset in
    // degrees. Returns 0 when the hack is disabled.
    static float Advance( unsigned int milliseconds );
    static void Reset();
};

#endif // MODHACKS_DRUNKCAMERAHACK_H
