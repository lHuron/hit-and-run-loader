#include <modhacks/hacks/DrunkCameraHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cmath>
#include <mutex>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;
    DrunkCameraHack::Settings sSettings = { -10.0f, 10.0f };
    double sTimeSeconds = 0.0;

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
            ModHackIds::DrunkCamera, false );
        DrunkCameraHack::Settings settings;
        settings.minDegrees = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::DrunkCamera, "MinDegrees", -10.0f ),
            -180.0f, 0.0f );
        settings.maxDegrees = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::DrunkCamera, "MaxDegrees", 10.0f ),
            0.0f, 180.0f );
        if( settings.minDegrees > settings.maxDegrees )
        {
            const float swap = settings.minDegrees;
            settings.minDegrees = settings.maxDegrees;
            settings.maxDegrees = swap;
        }
        sSettings = settings;
        sTimeSeconds = 0.0;
    }
}

bool DrunkCameraHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

DrunkCameraHack::Settings DrunkCameraHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

float DrunkCameraHack::Advance( unsigned int milliseconds )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled )
    {
        sTimeSeconds = 0.0;
        return 0.0f;
    }
    unsigned int dt = milliseconds;
    if( dt > 250u )
    {
        dt = 250u; // avoid a jump after a loading pause
    }
    sTimeSeconds += static_cast< double >( dt ) * 0.001;
    const double phase = sTimeSeconds * 2.1;
    const double wave = 0.72 * std::sin( phase ) +
                        0.28 * std::sin( phase * 1.73 + 0.9 );
    const double mid = 0.5 *
        ( static_cast< double >( sSettings.minDegrees ) +
          static_cast< double >( sSettings.maxDegrees ) );
    const double half = 0.5 *
        ( static_cast< double >( sSettings.maxDegrees ) -
          static_cast< double >( sSettings.minDegrees ) );
    return static_cast< float >( mid + half * wave );
}

void DrunkCameraHack::Reset()
{
    std::lock_guard< std::mutex > lock( sMutex );
    sTimeSeconds = 0.0;
}
