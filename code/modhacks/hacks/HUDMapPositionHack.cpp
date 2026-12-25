#include <modhacks/hacks/HUDMapPositionHack.h>
#include <modhacks/hacks/AspectRatioSupportHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    unsigned long long sSettingsRevision = ~0ull;
    HUDMapPositionHack::Settings sSettings;

    int ParsePosition( const std::string& raw, int fallback )
    {
        if( raw.empty() )
        {
            return fallback;
        }
        char* end = NULL;
        long parsed = std::strtol( raw.c_str(), &end, 10 );
        if( end == raw.c_str() || *end != '\0' )
        {
            return fallback;
        }
        if( parsed < HUDMapPositionHack::TOP_LEFT )
        {
            return HUDMapPositionHack::TOP_LEFT;
        }
        if( parsed >= HUDMapPositionHack::NUM_CORNERS )
        {
            return HUDMapPositionHack::BOTTOM_RIGHT;
        }
        return static_cast< int >( parsed );
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        const unsigned long long settingsRevision =
            MobileModLoader::ModManager::GetInstance().GetSettingsRevision();
        if( revision == sRevision &&
            settingsRevision == sSettingsRevision )
        {
            return;
        }
        sRevision = revision;
        sSettingsRevision = settingsRevision;

        sSettings.enabled = AspectRatioSupportHack::IsEnabled();
        int position = HUDMapPositionHack::TOP_RIGHT;
        std::string raw;
        if( MobileModLoader::GetBuiltinHackOption(
                ModHackIds::AspectRatioSupport, "HUDMapPosition", raw ) )
        {
            position = ParsePosition( raw, position );
        }
        sSettings.position = HUDMapPositionHack::ClampPosition( position );
    }
}

int HUDMapPositionHack::ClampPosition( int position )
{
    if( position < TOP_LEFT )
    {
        return TOP_LEFT;
    }
    if( position >= NUM_CORNERS )
    {
        return BOTTOM_RIGHT;
    }
    return position;
}

bool HUDMapPositionHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings.enabled;
}

HUDMapPositionHack::Settings HUDMapPositionHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

int HUDMapPositionHack::GetPosition()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings.position;
}

void HUDMapPositionHack::ComputeCornerCenter(
    int position,
    float canvasWidth, float canvasHeight,
    float radarWidth, float radarHeight,
    float margin,
    float& centerX, float& centerY )
{
    if( !std::isfinite( canvasWidth ) || canvasWidth <= 0.0f ||
        !std::isfinite( canvasHeight ) || canvasHeight <= 0.0f )
    {
        centerX = 0.0f;
        centerY = 0.0f;
        return;
    }
    if( !std::isfinite( radarWidth ) || radarWidth < 0.0f )
    {
        radarWidth = 0.0f;
    }
    if( !std::isfinite( radarHeight ) || radarHeight < 0.0f )
    {
        radarHeight = 0.0f;
    }
    if( !std::isfinite( margin ) || margin < 0.0f )
    {
        margin = 0.0f;
    }

    const int corner = ClampPosition( position );
    const bool left = ( corner == TOP_LEFT || corner == BOTTOM_LEFT );
    const bool top = ( corner == TOP_LEFT || corner == TOP_RIGHT );
    const float halfWidth = radarWidth * 0.5f;
    const float halfHeight = radarHeight * 0.5f;

    // Position in the same HUD design canvas as every other Hud.pag element.
    // Scrooby design Y grows upward (0 bottom, canvasHeight top), so "top"
    // corners use the high Y end of the canvas. The Foreground layer
    // transform (AspectRatioSupport, legacy widescreen) scales the radar
    // together with the rest of the HUD.
    centerX = left ? ( margin + halfWidth )
                   : ( canvasWidth - margin - halfWidth );
    centerY = top ? ( canvasHeight - margin - halfHeight )
                  : ( margin + halfHeight );
}

void HUDMapPositionHack::ComputeCornerOffset(
    int position,
    float canvasWidth, float canvasHeight,
    float radarWidth, float radarHeight,
    float margin,
    float referenceCenterX, float referenceCenterY,
    float& offsetX, float& offsetY )
{
    float centerX = 0.0f;
    float centerY = 0.0f;
    ComputeCornerCenter( position, canvasWidth, canvasHeight,
                         radarWidth, radarHeight, margin,
                         centerX, centerY );
    offsetX = centerX - referenceCenterX;
    offsetY = centerY - referenceCenterY;
}
