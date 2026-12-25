#ifndef MODHACKS_FRAMERATECOUNTERHACK_H
#define MODHACKS_FRAMERATECOUNTERHACK_H

//=============================================================================
// Frame Rate Counter hack
//
// Built-in launcher hack (FrameRateCounter). Accumulates frame timings and
// draws an FPS overlay in the render loop with configurable method, update
// interval, decimals, position, background style and colours.
//=============================================================================

class FrameRateCounterHack
{
public:
    struct Settings
    {
        int method; // 0 Count Frames Each Second, 1 Average Frame Interval, 2 Radical Average
        float updateInterval; // seconds
        int decimalPlaces;
        int position; // 0 Top Left, 1 Top Right, 2 Bottom Right, 3 Bottom Left
        int backgroundStyle; // 0 None, 1 Drop Shadow, 2 Rectangle
        unsigned int foregroundColour; // 0xAARRGGBB
        unsigned int backgroundColour; // 0xAARRGGBB
        float backgroundAlpha;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    static void OnFrame( unsigned int elapsedMs );
    static void Render( int viewportWidth, int viewportHeight );
    static void Reset();
};

#endif // MODHACKS_FRAMERATECOUNTERHACK_H
