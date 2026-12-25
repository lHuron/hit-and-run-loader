#ifndef MODHACKS_ORBITCAMERAHACK_H
#define MODHACKS_ORBITCAMERAHACK_H

//=============================================================================
// On Foot Orbit Camera hack
//
// Built-in launcher hack (OrbitCamera). When enabled it replaces only the
// normal on-foot WalkerCam camera with a touch/gamepad-controlled orbit
// camera. When disabled, WalkerCam keeps its original behaviour untouched.
//=============================================================================

struct OrbitCameraSettings
{
    float sensitivityX;
    float sensitivityY;
    float sensitivityZ;
    int resetRotXMode; // 0 = Never, 1 = When Moving, 2 = Always
    bool maintainRotationWhenMoving;
    bool maintainTargetWhenMoving;
    bool noInAirWalkerCam;
    bool zoomEasing;
    bool allowObscuredPlayer;
    bool gamepadY;
    float gamepadSensitivityY;
};

class OrbitCameraHack
{
public:
    static bool IsEnabled();
    static OrbitCameraSettings GetSettings();
};

#endif // MODHACKS_ORBITCAMERAHACK_H
