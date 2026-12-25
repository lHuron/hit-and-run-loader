#ifndef CUSTOMHEADLIGHTSHACK_H
#define CUSTOMHEADLIGHTSHACK_H

//=============================================================================
// Custom Headlights hack
//
// Per-level headlight and taillight brightness from a mod's
// CustomHeadlights.ini:
//
//   [CustomHeadlights]   [CustomTaillights]
//   8=0.0                8=0.0            ; level 1
//   ...
//   14=0.6               14=0.4           ; level 7
//
// Keys are level index + 8 (the numbering used by the launcher hack).
//=============================================================================

class CustomHeadlightsHack
{
public:
    // Returns the configured scale for a level index (0 = L1 ... 6 = L7),
    // or a negative value when no enabled mod overrides that level.
    static float GetHeadlightScale( int levelIndex );
    static float GetTaillightScale( int levelIndex );
};

#endif // CUSTOMHEADLIGHTSHACK_H
