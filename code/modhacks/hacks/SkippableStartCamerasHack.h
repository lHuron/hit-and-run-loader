#ifndef MODHACKS_SKIPPABLESTARTCAMERASHACK_H
#define MODHACKS_SKIPPABLESTARTCAMERASHACK_H

//=============================================================================
// Skippable Start Cameras hack
//
// Built-in launcher hack (SkippableStartCameras). When enabled, mission start
// animated cameras become skippable depending on the camera category:
//   MissionStartCameras (default true), StreetRaceCameras (default false),
//   BonusGameCamera (default false), read from [HackOptions].
//=============================================================================

class SkippableStartCamerasHack
{
public:
    enum StartCameraKind
    {
        START_CAMERA_MISSION = 0,
        START_CAMERA_STREET_RACE,
        START_CAMERA_BONUS_GAME
    };

    struct Settings
    {
        bool missionStartCameras;
        bool streetRaceCameras;
        bool bonusGameCamera;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    static bool ShouldAllowSkip( StartCameraKind kind );
};

#endif // MODHACKS_SKIPPABLESTARTCAMERASHACK_H
