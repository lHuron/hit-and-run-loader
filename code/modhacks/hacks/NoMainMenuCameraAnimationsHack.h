#ifndef MODHACKS_NOMAINMENUCAMERAANIMATIONSHACK_H
#define MODHACKS_NOMAINMENUCAMERAANIMATIONSHACK_H

//=============================================================================
// NoMainMenuCameraAnimations.
//
// Disables the 3D frontend / main-menu CamAndSet camera transition
// animations. Mods that replace camset.p3d with a static menu scene (whose
// file has no CamAndSet animation controller) request this hack so leaving
// the main menu towards the loading screen does not assert or crash.
//=============================================================================

class NoMainMenuCameraAnimationsHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_NOMAINMENUCAMERAANIMATIONSHACK_H
