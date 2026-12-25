#include <modhacks/hacks/3DPhoneBoothPreviewSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const char* const kDefaultBackgroundPath =
        "art\\frontend\\scrooby\\resource\\pure3d\\rewardbg.p3d";
    const float kDefaultRadius = 3.6f;
    const float kMinimumRadius = 0.1f;
    const float kMaximumRadius = 128.0f;
    const std::size_t kMaxPathLength = 127;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    PhoneBoothPreviewSupport3DHack::Config sConfig;

    bool ParseBool( const std::string& text, bool& value )
    {
        const std::string lower = ModHack::ToLower( text );
        if( lower == "1" || lower == "true" || lower == "yes" ||
            lower == "on" )
        {
            value = true;
            return true;
        }
        if( lower == "0" || lower == "false" || lower == "no" ||
            lower == "off" )
        {
            value = false;
            return true;
        }
        return false;
    }

    std::string NormalizePath( const std::string& raw )
    {
        std::string value;
        value.reserve( raw.size() );
        char previous = '\0';
        for( std::size_t i = 0; i < raw.size(); ++i )
        {
            char c = raw[ i ];
            if( c == '/' )
            {
                c = '\\';
            }
            if( c == '\\' && previous == '\\' )
            {
                continue;
            }
            value.push_back( c );
            previous = c;
        }
        if( value.size() > kMaxPathLength )
        {
            value.erase( kMaxPathLength );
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
        sConfig = PhoneBoothPreviewSupport3DHack::Config();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::PhoneBoothPreviewSupport3D ) )
        {
            return;
        }

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "3DPhoneBoothPreviewSupport.ini",
                                               entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].section,
                                                 "Miscellaneous" ) )
            {
                continue;
            }
            const std::string key = ModHack::ToLower( entries[ i ].key );
            if( key == "backgroundpath" )
            {
                const std::string path = NormalizePath( entries[ i ].value );
                if( !path.empty() &&
                    !ModHack::EqualsCaseInsensitive( path, "NULL" ) )
                {
                    sConfig.backgroundPath = path;
                }
            }
            else if( key == "fullscreen" )
            {
                bool value = sConfig.fullScreen;
                if( ParseBool( entries[ i ].value, value ) )
                {
                    sConfig.fullScreen = value;
                }
            }
            else if( key == "darkenlockedcars" )
            {
                bool value = sConfig.darkenLockedCars;
                if( ParseBool( entries[ i ].value, value ) )
                {
                    sConfig.darkenLockedCars = value;
                }
            }
            else if( key == "radius" )
            {
                const std::string text = entries[ i ].value;
                if( text.empty() )
                {
                    continue;
                }
                char* end = NULL;
                const double parsed = std::strtod( text.c_str(), &end );
                if( end == text.c_str() || *end != '\0' ||
                    !std::isfinite( parsed ) || parsed <= 0.0 )
                {
                    continue;
                }
                float radius = static_cast< float >( parsed );
                if( radius < kMinimumRadius )
                {
                    radius = kMinimumRadius;
                }
                if( radius > kMaximumRadius )
                {
                    radius = kMaximumRadius;
                }
                sConfig.radius = radius;
            }
        }
    }
}

PhoneBoothPreviewSupport3DHack::Config::Config()
    : backgroundPath( kDefaultBackgroundPath ),
      darkenLockedCars( false ),
      fullScreen( true ),
      radius( kDefaultRadius )
{
}

bool PhoneBoothPreviewSupport3DHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::PhoneBoothPreviewSupport3D );
}

PhoneBoothPreviewSupport3DHack::Config
PhoneBoothPreviewSupport3DHack::GetConfig()
{
    if( !IsEnabled() )
    {
        return Config();
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sConfig;
}
