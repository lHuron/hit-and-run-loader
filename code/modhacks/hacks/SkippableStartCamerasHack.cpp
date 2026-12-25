#include <modhacks/hacks/SkippableStartCamerasHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <mutex>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;
    SkippableStartCamerasHack::Settings sSettings = { true, false, false };

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sEnabled = ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::SkippableStartCameras, false );
        SkippableStartCamerasHack::Settings settings;
        settings.missionStartCameras =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::SkippableStartCameras,
                "MissionStartCameras", true );
        settings.streetRaceCameras =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::SkippableStartCameras,
                "StreetRaceCameras", false );
        settings.bonusGameCamera =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::SkippableStartCameras,
                "BonusGameCamera", false );
        sSettings = settings;
    }
}

bool SkippableStartCamerasHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

SkippableStartCamerasHack::Settings SkippableStartCamerasHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

bool SkippableStartCamerasHack::ShouldAllowSkip( StartCameraKind kind )
{
    const Settings settings = GetSettings();
    if( !IsEnabled() )
    {
        return false;
    }
    switch( kind )
    {
    case START_CAMERA_STREET_RACE:
        return settings.streetRaceCameras;
    case START_CAMERA_BONUS_GAME:
        return settings.bonusGameCamera;
    case START_CAMERA_MISSION:
    default:
        return settings.missionStartCameras;
    }
}
