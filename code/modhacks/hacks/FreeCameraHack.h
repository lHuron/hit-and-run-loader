#ifndef MODHACKS_FREECAMERAHACK_H
#define MODHACKS_FREECAMERAHACK_H

//=============================================================================
// Free Camera and No Clip hack
//
// Built-in launcher hack (FreeCamera). When Free Camera is active the active
// SuperCam update is bypassed and a detached fly camera is driven by the
// left virtual stick (movement), right stick / touch drag (look), pinch
// (FOV zoom), gamepad triggers (up/down) and touch FREE/NOCLIP buttons.
// No Clip disables collisions on the player character while enabled.
//=============================================================================

class tPointCamera;
class SuperCamController;

class FreeCameraHack
{
public:
    struct Settings
    {
        float moveSpeed;
        float rotateSpeed;
        float zoomSpeed;
        bool invertHorizontalRotationWhenUpsideDown;
        bool rotationRespectsRoll;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    static bool IsActive();
    static bool IsNoClip();

    static void RequestToggleFreeCam();
    static void RequestToggleNoClip();

    // Called from SuperCamCentral::Update every frame. Returns true while
    // the detached free camera is active (the caller must skip the normal
    // SuperCam update and collision sphere update).
    static bool Update( unsigned int milliseconds, tPointCamera* camera,
                        SuperCamController* controller );

    static void Reset();
};

#endif // MODHACKS_FREECAMERAHACK_H
