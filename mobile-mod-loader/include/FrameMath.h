#ifndef MOBILE_MOD_LOADER_FRAME_MATH_H
#define MOBILE_MOD_LOADER_FRAME_MATH_H

//=============================================================================
// Frame pacing / frame-rate counter math shared by the engine hooks and the
// host tests. Keep this header free of game, RAD, SDL and loader headers.
//=============================================================================

#include <string>

namespace MobileModLoader
{
    namespace FrameMath
    {
        // Target period for a frame rate, clamped to a sane range.
        unsigned int TargetFrameMicros( int targetFrameRate );

        // Microseconds to wait after `workMicros` of work to keep the target
        // frame rate. Returns 0 when the frame is already late.
        unsigned int SleepMicrosForWork( int targetFrameRate,
                                         unsigned int workMicros );

        // True when a frame limiter should pace in this context. Loading
        // screens and menus can be exempted independently.
        bool ShouldLimitFrameRate( bool limitWhileLoading,
                                   bool limitWhileMenus,
                                   bool isLoading, bool isMenu );

        // Frame-rate counter methods (0 = Count Frames Each Second,
        // 1 = Average Frame Interval, 2 = Radical Average Frame Time).
        double FpsFromTotal( unsigned int frames, double elapsedMs );
        double FpsFromRmsFrameMs( double sumSquaredFrameMs,
                                  unsigned int frames );

        // Formats e.g. 59.9 with a fixed number of decimals (0..2).
        std::string FormatFrameRate( double fps, int decimalPlaces );

        // Parses 0xAARRGGBB / #AARRGGBB / 0xRRGGBB into ARGB (0xAARRGGBB).
        unsigned int ParseColourArgb( const std::string& text,
                                      unsigned int fallback );

        // Multiplies the alpha channel of an ARGB colour by [0..1].
        unsigned int ScaleColourAlpha( unsigned int argb, double alpha );
    }
}

#endif // MOBILE_MOD_LOADER_FRAME_MATH_H
