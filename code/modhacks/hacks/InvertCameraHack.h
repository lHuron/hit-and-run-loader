#ifndef MODHACKS_INVERTCAMERAHACK_H
#define MODHACKS_INVERTCAMERAHACK_H

//=============================================================================
// Invert Camera Controls hack
//
// Built-in launcher hack (InvertCameraControls). When enabled it forces the
// runtime inverted-camera flag used by SuperCamCentral::IsInvertedCameraEnabled
// (the same flag controlled by the in-game InvertCamControl pause option).
// The existing pause-menu / configuration value is preserved underneath, so
// turning the switch off restores the player's previous setting.
//=============================================================================

class InvertCameraHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_INVERTCAMERAHACK_H
