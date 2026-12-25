#ifndef MOBILE_MOD_LOADER_HACK_SETTINGS_H
#define MOBILE_MOD_LOADER_HACK_SETTINGS_H

#include <string>

namespace MobileModLoader
{
    // Parsing helpers shared by the hack setting APIs. Kept free of the
    // registry so they can be tested on their own.
    namespace HackSettings
    {
        // Strict numeric value: the whole string must be a finite number.
        // Empty strings, trailing characters, NaN and infinity are rejected.
        // On success the value is clamped to [minimum, maximum].
        bool ParseFloat( const std::string& text, float minimum, float maximum,
                         float& value );

        // Canonical decimal representation for a parsed hack option value
        // (compact, no trailing zeroes) so the UI and ModLoader.ini agree.
        std::string FormatFloat( float value );

        // Key used by per-level tables (levelIndex + keyOffset). The launcher
        // numbers CustomHeadlights levels 8..14 for L1..L7.
        std::string LevelKey( int levelIndex, int keyOffset );
    }
}

#endif // MOBILE_MOD_LOADER_HACK_SETTINGS_H
