#include <modhacks/hacks/FrameLimiterHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>
#include <FrameMath.h>

#include <radtime.hpp>
#include <radthread.hpp>
#include <p3d/utility.hpp>
#include <p3d/loadmanager.hpp>

#if defined( RAD_ANDROID ) || defined( __linux__ )
#include <unistd.h>
#endif

#include <mutex>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = true;
    FrameLimiterHack::Settings sSettings = {
        60, false, true, 0, 30, true, false
    };

    int ClampInt( int value, int minimum, int maximum )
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
            ModHackIds::FrameLimiter, true );
        FrameLimiterHack::Settings settings;
        settings.targetFrameRate = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameLimiter, "TargetFrameRate", 60 ),
            1, 1000 );
        settings.limitWhileOnLoadingScreens =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FrameLimiter,
                "LimitWhileOnLoadingScreens", false );
        settings.limitWhileOnMenus =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FrameLimiter, "LimitWhileOnMenus", true );
        settings.method = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameLimiter, "Method", 0 ),
            0, 3 );
        settings.compensationLimitMs = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameLimiter, "CompensationLimit", 30 ),
            0, 10000 );
        settings.highResolutionTimer =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FrameLimiter, "HighResolutionTimer", true );
        settings.loadFilesWhileWaiting =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FrameLimiter, "LoadFilesWhileWaiting", false );
        sSettings = settings;
    }

    unsigned int NowMicros()
    {
        if( sSettings.highResolutionTimer )
        {
            return radTimeGetMicroseconds();
        }
        return radTimeGetMilliseconds() * 1000u;
    }

    void SleepMicros( unsigned int micros )
    {
        if( micros == 0 )
        {
            return;
        }
#if defined( RAD_ANDROID ) || defined( __linux__ )
        if( sSettings.highResolutionTimer )
        {
            if( micros >= 1000u )
            {
                usleep( micros );
            }
            else
            {
                usleep( 1 );
            }
            return;
        }
#endif
        unsigned int ms = ( micros + 999u ) / 1000u;
        if( ms == 0 )
        {
            ms = 1;
        }
        radThreadSleep( ms );
    }

    void ServiceLoadingWhileWaiting()
    {
        if( sSettings.loadFilesWhileWaiting && p3d::loadManager != NULL )
        {
            p3d::loadManager->SwitchTask();
        }
    }
}

bool FrameLimiterHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

FrameLimiterHack::Settings FrameLimiterHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

void FrameLimiterHack::Pace( unsigned int frameStartMicros,
                             bool isLoading, bool isMenu )
{
    FrameLimiterHack::Settings settings;
    {
        std::lock_guard< std::mutex > lock( sMutex );
        ReloadIfNeeded();
        if( !sEnabled )
        {
            return;
        }
        settings = sSettings;
    }

    if( !MobileModLoader::FrameMath::ShouldLimitFrameRate(
            settings.limitWhileOnLoadingScreens,
            settings.limitWhileOnMenus, isLoading, isMenu ) )
    {
        return;
    }

    const unsigned int target =
        MobileModLoader::FrameMath::TargetFrameMicros(
            settings.targetFrameRate );
    const unsigned int now = NowMicros();
    const unsigned int work = now - frameStartMicros;
    if( work >= target )
    {
        // Compensate small overruns on the next paced frame; a long stall
        // (bigger than CompensationLimit) simply restarts pacing.
        if( work > target +
            static_cast< unsigned int >( settings.compensationLimitMs ) * 1000u )
        {
            return;
        }
        return;
    }

    const unsigned int spinReserve =
        ( settings.highResolutionTimer &&
          ( settings.method == 0 || settings.method == 3 ) ) ? 1500u : 0u;

    unsigned int nowLoop = now;
    while( true )
    {
        const int remainingSigned =
            static_cast< int >( ( frameStartMicros + target ) - nowLoop );
        if( remainingSigned <= 0 )
        {
            break;
        }
        const unsigned int remaining =
            static_cast< unsigned int >( remainingSigned );

        if( settings.method == 2 )
        {
            ServiceLoadingWhileWaiting();
            nowLoop = NowMicros();
            if( !settings.highResolutionTimer )
            {
                radThreadSleep( 0 );
            }
            continue;
        }

        if( settings.method == 1 )
        {
            ServiceLoadingWhileWaiting();
            SleepMicros( remaining );
            nowLoop = NowMicros();
            continue;
        }

        if( remaining > spinReserve + 500u )
        {
            unsigned int chunk = remaining - spinReserve - 500u;
            if( chunk > 4000u )
            {
                chunk = 4000u;
            }
            ServiceLoadingWhileWaiting();
            SleepMicros( chunk );
        }
        else if( remaining > spinReserve )
        {
            ServiceLoadingWhileWaiting();
            SleepMicros( remaining - spinReserve );
        }
        nowLoop = NowMicros();
    }
}
