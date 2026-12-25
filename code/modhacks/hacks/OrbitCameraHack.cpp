#include <modhacks/hacks/OrbitCameraHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cstdlib>
#include <mutex>
#include <string>

namespace
{
    const float kDefaultSensitivityX = 0.19f;
    const float kDefaultSensitivityY = 0.19f;
    const float kDefaultSensitivityZ = 0.5f;
    const float kDefaultGamepadSensitivityY = 2.3f;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;
    OrbitCameraSettings sSettings = {
        kDefaultSensitivityX,
        kDefaultSensitivityY,
        kDefaultSensitivityZ,
        0,
        true,
        true,
        true,
        true,
        true,
        false,
        kDefaultGamepadSensitivityY
    };

    float ClampFloat( float value, float minimum, float maximum )
    {
        if( value < minimum )
        {
            return minimum;
        }
        if( value > maximum )
        {
            return maximum;
        }
        return value;
    }

    std::string ToLower( std::string text )
    {
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            char& c = text[ i ];
            if( c >= 'A' && c <= 'Z' )
            {
                c = static_cast< char >( c - 'A' + 'a' );
            }
        }
        return text;
    }

    std::string TrimSpaces( const std::string& text )
    {
        std::size_t start = 0;
        while( start < text.size() &&
               ( text[ start ] == ' ' || text[ start ] == '\t' ||
                 text[ start ] == '\r' || text[ start ] == '\n' ) )
        {
            ++start;
        }
        std::size_t end = text.size();
        while( end > start &&
               ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                 text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
        {
            --end;
        }
        return text.substr( start, end - start );
    }

    int ParseResetRotXMode( int fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption(
                ModHackIds::OrbitCamera, "RestRotXMode", raw ) )
        {
            return fallback;
        }
        raw = ToLower( TrimSpaces( raw ) );
        if( raw.empty() )
        {
            return fallback;
        }
        char* end = NULL;
        const long value = std::strtol( raw.c_str(), &end, 10 );
        if( end != raw.c_str() && *end == '\0' )
        {
            return value < 0 ? 0 : ( value > 2 ? 2 : static_cast< int >( value ) );
        }
        if( raw == "never" )
        {
            return 0;
        }
        if( raw == "whenmoving" || raw == "when moving" || raw == "when_moving" )
        {
            return 1;
        }
        if( raw == "always" )
        {
            return 2;
        }
        return fallback;
    }

    void LoadSettings()
    {
        OrbitCameraSettings settings;
        settings.sensitivityX = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::OrbitCamera, "SensitivityX", kDefaultSensitivityX ),
            0.01f, 20.0f );
        settings.sensitivityY = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::OrbitCamera, "SensitivityY", kDefaultSensitivityY ),
            0.01f, 20.0f );
        settings.sensitivityZ = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::OrbitCamera, "SensitivityZ", kDefaultSensitivityZ ),
            0.01f, 20.0f );
        settings.resetRotXMode = ParseResetRotXMode( 0 );
        settings.maintainRotationWhenMoving =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "MaintainRotationWhenMoving", true );
        settings.maintainTargetWhenMoving =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "MaintainTargetWhenMoving", true );
        settings.noInAirWalkerCam =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "NoInAirWalkerCam", true );
        settings.zoomEasing =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "ZoomEasing", true );
        settings.allowObscuredPlayer =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "AllowObscuredPlayer", true );
        settings.gamepadY =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::OrbitCamera, "GamepadY", false );
        settings.gamepadSensitivityY = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::OrbitCamera, "GamepadSensitivityY",
                kDefaultGamepadSensitivityY ),
            0.1f, 20.0f );
        sSettings = settings;
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sEnabled = MobileModLoader::IsBuiltinHackEnabled(
            ModHackIds::OrbitCamera, false );
        LoadSettings();
    }

    const OrbitCameraSettings& CurrentSettings()
    {
        std::lock_guard< std::mutex > lock( sMutex );
        ReloadIfNeeded();
        return sSettings;
    }
}

bool OrbitCameraHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

OrbitCameraSettings OrbitCameraHack::GetSettings()
{
    return CurrentSettings();
}
