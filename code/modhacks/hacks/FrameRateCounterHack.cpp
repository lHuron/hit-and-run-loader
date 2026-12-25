#include <modhacks/hacks/FrameRateCounterHack.h>

#include <modhacks/ModHackManager.h>
#include <modhacks/ModOverlay.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>
#include <FrameMath.h>

#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;
    // Port default: top-left corner (Position=0) even though the PC launcher
    // metadata uses Bottom Right by default, so the counter stays readable
    // above the touch HUD and doesn't overlap the bottom-right controls.
    FrameRateCounterHack::Settings sSettings = {
        2, 0.5f, 1, 0, 1, 0xFFFFFFFFu, 0xFF000000u, 0.5f
    };

    // Frame counter accumulator state (updated once per rendered frame).
    double sWindowMs = 0.0;
    double sSumSquaredFrameMs = 0.0;
    unsigned int sFrames = 0;
    double sDisplayFps = 0.0;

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

    std::string LowerTrim( const std::string& text )
    {
        std::string result;
        result.reserve( text.size() );
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            char c = text[ i ];
            if( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
            {
                continue;
            }
            if( c >= 'A' && c <= 'Z' )
            {
                c = static_cast< char >( c - 'A' + 'a' );
            }
            result += c;
        }
        return result;
    }

    unsigned int ParseColourOption( const char* key, unsigned int fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption(
                ModHackIds::FrameRateCounter, key, raw ) )
        {
            return fallback;
        }
        if( LowerTrim( raw ) == "white" )
        {
            return 0xFFFFFFFFu;
        }
        if( LowerTrim( raw ) == "black" )
        {
            return 0xFF000000u;
        }
        return MobileModLoader::FrameMath::ParseColourArgb( raw, fallback );
    }

    void ResetAccumulators()
    {
        sWindowMs = 0.0;
        sSumSquaredFrameMs = 0.0;
        sFrames = 0;
        sDisplayFps = 0.0;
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
            ModHackIds::FrameRateCounter, false );
        FrameRateCounterHack::Settings settings;
        settings.method = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameRateCounter, "Method", 2 ),
            0, 2 );
        settings.updateInterval = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::FrameRateCounter, "UpdateInterval", 0.5f ),
            0.0f, 60.0f );
        settings.decimalPlaces = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameRateCounter, "DecimalPlaces", 1 ),
            0, 2 );
        settings.position = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameRateCounter, "Position", 0 ),
            0, 3 );
        settings.backgroundStyle = ClampInt(
            ModHackManager::GetBuiltinHackIntOption(
                ModHackIds::FrameRateCounter, "BackgroundStyle", 1 ),
            0, 2 );
        settings.foregroundColour =
            ParseColourOption( "ForegroundColour", 0xFFFFFFFFu );
        settings.backgroundColour =
            ParseColourOption( "BackgroundColour", 0xFF000000u );
        settings.backgroundAlpha = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::FrameRateCounter, "BackgroundAlpha", 0.5f ),
            0.0f, 1.0f );
        sSettings = settings;
        ResetAccumulators();
    }
}

bool FrameRateCounterHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

FrameRateCounterHack::Settings FrameRateCounterHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

void FrameRateCounterHack::Reset()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ResetAccumulators();
}

void FrameRateCounterHack::OnFrame( unsigned int elapsedMs )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled )
    {
        ResetAccumulators();
        return;
    }

    double frameMs = static_cast< double >( elapsedMs );
    if( frameMs <= 0.0 )
    {
        frameMs = 1.0;
    }
    if( frameMs > 1000.0 )
    {
        frameMs = 1000.0;
    }

    const double windowTargetMs =
        sSettings.method == 0
            ? 1000.0
            : std::max( 1.0,
                        static_cast< double >( sSettings.updateInterval ) *
                            1000.0 );

    sWindowMs += frameMs;
    sSumSquaredFrameMs += frameMs * frameMs;
    ++sFrames;

    if( sWindowMs >= windowTargetMs )
    {
        if( sSettings.method == 2 )
        {
            sDisplayFps = MobileModLoader::FrameMath::FpsFromRmsFrameMs(
                sSumSquaredFrameMs, sFrames );
        }
        else
        {
            sDisplayFps = MobileModLoader::FrameMath::FpsFromTotal(
                sFrames, sWindowMs );
        }
        sWindowMs = 0.0;
        sSumSquaredFrameMs = 0.0;
        sFrames = 0;
    }
}

void FrameRateCounterHack::Render( int viewportWidth, int viewportHeight )
{
    FrameRateCounterHack::Settings settings;
    double fps = 0.0;
    {
        std::lock_guard< std::mutex > lock( sMutex );
        ReloadIfNeeded();
        if( !sEnabled )
        {
            return;
        }
        settings = sSettings;
        fps = sDisplayFps;
    }
    if( viewportWidth <= 0 || viewportHeight <= 0 )
    {
        return;
    }

    const float scale = viewportHeight >= 1000 ? 2.4f :
                        ( viewportHeight >= 640 ? 1.8f : 1.4f );
    const std::string text =
        MobileModLoader::FrameMath::FormatFrameRate(
            fps, settings.decimalPlaces );
    const int textWidth = ModScreenOverlay::MeasureTextWidth(
        text.c_str(), scale );
    const int textHeight = ModScreenOverlay::MeasureTextHeight( scale );
    const int margin = static_cast< int >( 14.0f * scale );

    int x = margin;
    int y = margin;
    switch( settings.position )
    {
    case 0: // Top Left
        x = margin;
        y = margin;
        break;
    case 1: // Top Right
        x = viewportWidth - textWidth - margin;
        y = margin;
        break;
    case 3: // Bottom Left
        x = margin;
        y = viewportHeight - textHeight - margin;
        break;
    case 2: // Bottom Right
    default:
        x = viewportWidth - textWidth - margin;
        y = viewportHeight - textHeight - margin;
        break;
    }

    ModScreenOverlay overlay( viewportWidth, viewportHeight );
    if( !overlay.IsValid() )
    {
        return;
    }

    if( settings.backgroundStyle == 2 )
    {
        const int pad = static_cast< int >( 5.0f * scale );
        const unsigned int background =
            MobileModLoader::FrameMath::ScaleColourAlpha(
                settings.backgroundColour,
                static_cast< double >( settings.backgroundAlpha ) );
        overlay.FillRect( x - pad, y - pad,
                          textWidth + pad * 2, textHeight + pad * 2,
                          background );
    }
    else if( settings.backgroundStyle == 1 )
    {
        const int offset = static_cast< int >( 2.0f * scale );
        overlay.DrawText( text.c_str(), x + offset, y + offset,
                          settings.backgroundColour, scale );
    }
    overlay.DrawText( text.c_str(), x, y, settings.foregroundColour, scale );
}
