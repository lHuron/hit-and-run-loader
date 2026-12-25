// Host tests for the AspectRatioSupport HUDMapPosition option: corner math
// in the shared 4:3 HUD canvas and persisted option parsing.

#include "MobileModLoader.h"
#include "ModHackIds.h"
#include "modhacks/hacks/HUDMapPositionHack.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#if defined( _WIN32 )
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
    int gChecks = 0;
    int gFailures = 0;

    void Check( bool condition, const char* expression, int line )
    {
        ++gChecks;
        if( !condition )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s\n", line, expression );
        }
    }

#define CHECK( expr ) Check( ( expr ), #expr, __LINE__ )

    bool Near( float a, float b, float epsilon = 0.001f )
    {
        return std::fabs( a - b ) <= epsilon;
    }

    std::string TempBase()
    {
        const char* tmp = std::getenv( "TMPDIR" );
        return tmp != NULL && tmp[ 0 ] != '\0' ? std::string( tmp )
                                                : std::string( "/tmp" );
    }

    std::string MakeTempDir()
    {
        std::string base = TempBase();
        if( !base.empty() && base[ base.size() - 1 ] == '/' )
        {
            base.erase( base.size() - 1 );
        }
#if defined( _WIN32 )
        const std::string path = base + "\\mml-hudmap-test";
        _mkdir( path.c_str() );
        return path;
#else
        std::string pattern = base + "/mml-hudmap-test-XXXXXX";
        std::vector< char > buffer( pattern.begin(), pattern.end() );
        buffer.push_back( '\0' );
        char* result = mkdtemp( &buffer[ 0 ] );
        return result != NULL ? std::string( result ) : std::string();
#endif
    }

    void RemoveDir( const std::string& path )
    {
#if defined( _WIN32 )
        _rmdir( path.c_str() );
#else
        rmdir( path.c_str() );
#endif
    }

    float OutX( float centerX, float scaleX )
    {
        return 320.0f + ( centerX - 320.0f ) * scaleX;
    }

    float OutY( float centerY, float scaleY )
    {
        return 240.0f + ( centerY - 240.0f ) * scaleY;
    }
}

int main()
{
    const float canvasWidth = 640.0f;
    const float canvasHeight = 480.0f;
    const float radarWidth = 152.0f * 0.9f;
    const float radarHeight = 152.0f * 0.9f;
    const float margin = 16.0f;
    const float halfWidth = radarWidth * 0.5f;
    const float halfHeight = radarHeight * 0.5f;

    float cx = 0.0f;
    float cy = 0.0f;

    // 1:1 scale: each corner keeps the margin from the design edges.
    // Scrooby design Y grows upward: top corners use the high Y end.
    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_LEFT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, margin + halfWidth ) );
    CHECK( Near( cy, canvasHeight - margin - halfHeight ) );

    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_RIGHT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, canvasWidth - margin - halfWidth ) );
    CHECK( Near( cy, canvasHeight - margin - halfHeight ) );

    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::BOTTOM_LEFT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, margin + halfWidth ) );
    CHECK( Near( cy, margin + halfHeight ) );

    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::BOTTOM_RIGHT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, canvasWidth - margin - halfWidth ) );
    CHECK( Near( cy, margin + halfHeight ) );

    // The radar lives in the same 4:3 HUD canvas as the other HUD elements.
    // Under AspectRatioSupport 20:9 the layer compresses the canvas with
    // scaleX=0.6 around the viewport center; the transformed radar corner
    // stays inside that central 4:3 region instead of touching the full
    // 20:9 screen edge.
    const float wideScaleX = 0.6f;
    const float regionLeft = 320.0f - 320.0f * wideScaleX;
    const float regionRight = 320.0f + 320.0f * wideScaleX;
    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_LEFT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, margin + halfWidth ) );
    CHECK( Near( cy, canvasHeight - margin - halfHeight ) );
    CHECK( Near( OutX( cx, wideScaleX ) - regionLeft,
                 ( margin + halfWidth ) * wideScaleX ) );
    CHECK( Near( OutY( cy, 1.0f ), canvasHeight - margin - halfHeight ) );

    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_RIGHT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, canvasWidth - margin - halfWidth ) );
    CHECK( Near( regionRight - OutX( cx, wideScaleX ),
                 ( margin + halfWidth ) * wideScaleX ) );
    CHECK( Near( OutY( cy, 1.0f ), canvasHeight - margin - halfHeight ) );

    // Legacy 16:9 widescreen layer scale (0.75) keeps the same canvas corner.
    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_RIGHT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, canvasWidth - margin - halfWidth ) );
    CHECK( Near( OutX( cx, 0.75f ),
                 ( 320.0f + 320.0f * 0.75f ) -
                     ( margin + halfWidth ) * 0.75f ) );

    // Invalid/out-of-range inputs fall back safely.
    HUDMapPositionHack::ComputeCornerCenter(
        99, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, canvasWidth - margin - halfWidth ) );
    CHECK( Near( cy, margin + halfHeight ) );
    HUDMapPositionHack::ComputeCornerCenter(
        HUDMapPositionHack::TOP_LEFT, 0.0f, 0.0f,
        radarWidth, radarHeight, margin, cx, cy );
    CHECK( Near( cx, 0.0f ) && Near( cy, 0.0f ) );
    CHECK( HUDMapPositionHack::ClampPosition( -5 ) ==
           HUDMapPositionHack::TOP_LEFT );
    CHECK( HUDMapPositionHack::ClampPosition( 7 ) ==
           HUDMapPositionHack::BOTTOM_RIGHT );

    // HUD Tweaks moves the authored radar chunks by its HUDOffset (for
    // example +100 px). Offsetting from the standard Hud.pag center (530,100)
    // preserves that authored shift instead of cancelling it.
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    HUDMapPositionHack::ComputeCornerOffset(
        HUDMapPositionHack::TOP_RIGHT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, 530.0f, 100.0f,
        offsetX, offsetY );
    CHECK( Near( offsetX,
                 canvasWidth - margin - halfWidth - 530.0f ) );
    CHECK( Near( offsetY,
                 canvasHeight - margin - halfHeight - 100.0f ) );
    // Unmodified page: loaded center (530,100) + offset = target corner.
    CHECK( Near( 530.0f + offsetX,
                 canvasWidth - margin - halfWidth ) );
    // HUD Tweaks +100 px in X: the same offset leaves the radar 100 px to
    // the right of the unmodified corner placement.
    const float hudTweaksLoadedCenterX = 630.0f;
    CHECK( Near( hudTweaksLoadedCenterX + offsetX,
                 canvasWidth - margin - halfWidth + 100.0f ) );

    HUDMapPositionHack::ComputeCornerOffset(
        HUDMapPositionHack::TOP_LEFT, canvasWidth, canvasHeight,
        radarWidth, radarHeight, margin, 530.0f, 100.0f,
        offsetX, offsetY );
    CHECK( Near( offsetX, margin + halfWidth - 530.0f ) );
    CHECK( Near( offsetY,
                 canvasHeight - margin - halfHeight - 100.0f ) );

    // Persisted toggle/option state.
    const std::string dir = MakeTempDir();
    CHECK( !dir.empty() );
    if( !dir.empty() )
    {
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        const std::string settingsPath = dir + "/ModLoader.ini";
        CHECK( manager.LoadModSettings( settingsPath ) );

        HUDMapPositionHack::Settings settings =
            HUDMapPositionHack::GetSettings();
        CHECK( !settings.enabled );
        CHECK( settings.position == HUDMapPositionHack::TOP_RIGHT );

        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, true ) );
        settings = HUDMapPositionHack::GetSettings();
        CHECK( settings.enabled );
        CHECK( settings.position == HUDMapPositionHack::TOP_RIGHT );

        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUDMapPosition", "0" ) );
        CHECK( HUDMapPositionHack::GetSettings().position ==
               HUDMapPositionHack::TOP_LEFT );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUDMapPosition", "2" ) );
        CHECK( HUDMapPositionHack::GetSettings().position ==
               HUDMapPositionHack::BOTTOM_LEFT );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUDMapPosition", "3" ) );
        CHECK( HUDMapPositionHack::GetSettings().position ==
               HUDMapPositionHack::BOTTOM_RIGHT );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUDMapPosition", "99" ) );
        CHECK( HUDMapPositionHack::GetSettings().position ==
               HUDMapPositionHack::BOTTOM_RIGHT );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUDMapPosition", "bogus" ) );
        CHECK( HUDMapPositionHack::GetSettings().position ==
               HUDMapPositionHack::TOP_RIGHT );

        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, false ) );
        CHECK( !HUDMapPositionHack::IsEnabled() );

        manager.LoadModSettings( std::string() );
        std::remove( settingsPath.c_str() );
        RemoveDir( dir );
    }

    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
