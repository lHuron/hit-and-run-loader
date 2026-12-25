// Host tests for AspectRatioSupportHack: settings parsing/caching, opt-in
// activation (explicit toggle and mod requests), FOV conversion, front-end
// scale factors and movie/letterbox layout math.

#include "MobileModLoader.h"
#include "ModHackIds.h"
#include "modhacks/hacks/AspectRatioSupportHack.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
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

    bool Near( float a, float b, float epsilon = 0.0005f )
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
        const std::string path = base + "\\mml-aspect-test";
        _mkdir( path.c_str() );
        return path;
#else
        std::string pattern = base + "/mml-aspect-test-XXXXXX";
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

    struct ArchiveFile
    {
        std::string name;
        std::string content;
    };

    class LspaWriter
    {
    public:
        LspaWriter() : m_Data() {}

        bool Write( const std::string& path,
                    const std::vector< ArchiveFile >& files )
        {
            m_Data.clear();
            AppendBytes( "LSPA", 4 );
            AppendU32( 5 );
            AppendU32( 0 );
            AppendU16( 0 );
            AppendU16( 512 );
            PadTo( 512 );

            AppendU16( 0 );
            AppendName( "" );
            AppendU16( static_cast< unsigned short >( files.size() ) );

            std::vector< std::size_t > sizePositions;
            std::vector< std::size_t > offsetPositions;
            for( std::size_t i = 0; i < files.size(); ++i )
            {
                AppendU16( 0 );
                PadTo( 512 );
                AppendU16( 0 );
                AppendName( files[ i ].name );
                sizePositions.push_back( m_Data.size() );
                AppendU64( 0 );
                offsetPositions.push_back( m_Data.size() );
                AppendU64( 0 );
                PadTo( 512 );
            }
            PadTo( 512 );

            for( std::size_t i = 0; i < files.size(); ++i )
            {
                const std::size_t offset = m_Data.size();
                AppendBytes( files[ i ].content.data(),
                             files[ i ].content.size() );
                PadTo( 512 );
                PatchU64( sizePositions[ i ],
                          static_cast< unsigned long long >(
                              files[ i ].content.size() ) );
                PatchU64( offsetPositions[ i ],
                          static_cast< unsigned long long >( offset ) );
            }

            std::ofstream out( path.c_str(),
                               std::ios::out | std::ios::binary );
            if( !out.is_open() )
            {
                return false;
            }
            if( !m_Data.empty() )
            {
                out.write( reinterpret_cast< const char* >( &m_Data[ 0 ] ),
                           static_cast< std::streamsize >( m_Data.size() ) );
            }
            return out.good();
        }

    private:
        void AppendU16( unsigned short value )
        {
            unsigned char raw[ 2 ];
            raw[ 0 ] = static_cast< unsigned char >( value );
            raw[ 1 ] = static_cast< unsigned char >( value >> 8 );
            m_Data.insert( m_Data.end(), raw, raw + 2 );
        }

        void AppendU32( unsigned int value )
        {
            unsigned char raw[ 4 ];
            for( int i = 0; i < 4; ++i )
            {
                raw[ i ] = static_cast< unsigned char >( value >> ( i * 8 ) );
            }
            m_Data.insert( m_Data.end(), raw, raw + 4 );
        }

        void AppendU64( unsigned long long value )
        {
            AppendU32( static_cast< unsigned int >( value ) );
            AppendU32( static_cast< unsigned int >( value >> 32 ) );
        }

        void AppendName( const std::string& name )
        {
            for( std::size_t i = 0; i < 512; i += 2 )
            {
                unsigned short unit = 0;
                if( i / 2 < name.size() )
                {
                    unit = static_cast< unsigned char >( name[ i / 2 ] );
                }
                AppendU16( unit );
            }
        }

        void AppendBytes( const void* data, std::size_t size )
        {
            const unsigned char* bytes =
                static_cast< const unsigned char* >( data );
            m_Data.insert( m_Data.end(), bytes, bytes + size );
        }

        void PadTo( std::size_t alignment )
        {
            while( ( m_Data.size() % alignment ) != 0 )
            {
                m_Data.push_back( 0 );
            }
        }

        void PatchU64( std::size_t offset, unsigned long long value )
        {
            for( int i = 0; i < 8; ++i )
            {
                m_Data[ offset + i ] =
                    static_cast< unsigned char >( value >> ( i * 8 ) );
            }
        }

        std::vector< unsigned char > m_Data;
    };
}

int main()
{
    const float baseAspect = 4.0f / 3.0f;
    const float wideAspect = 16.0f / 9.0f;
    const float pi = 3.14159265358979323846f;

    // Aspect ratio parsing and resolution.
    float aspect = 0.0f;
    CHECK( AspectRatioSupportHack::ParseAspectRatio( "16:9", aspect ) );
    CHECK( Near( aspect, wideAspect ) );
    CHECK( AspectRatioSupportHack::ParseAspectRatio( " 4 : 3 ", aspect ) );
    CHECK( Near( aspect, baseAspect ) );
    CHECK( AspectRatioSupportHack::ParseAspectRatio( "16/10", aspect ) );
    CHECK( Near( aspect, 1.6f ) );
    CHECK( AspectRatioSupportHack::ParseAspectRatio( "16x9", aspect ) );
    CHECK( Near( aspect, wideAspect ) );
    CHECK( AspectRatioSupportHack::ParseAspectRatio( "20:9", aspect ) );
    CHECK( Near( aspect, 20.0f / 9.0f ) );
    CHECK( AspectRatioSupportHack::ParseAspectRatio( "1.5", aspect ) );
    CHECK( Near( aspect, 1.5f ) );
    CHECK( !AspectRatioSupportHack::ParseAspectRatio( "", aspect ) );
    CHECK( !AspectRatioSupportHack::ParseAspectRatio( "16:", aspect ) );
    CHECK( !AspectRatioSupportHack::ParseAspectRatio( "0:1", aspect ) );
    CHECK( !AspectRatioSupportHack::ParseAspectRatio( "-4:3", aspect ) );
    CHECK( !AspectRatioSupportHack::ParseAspectRatio( "bogus", aspect ) );

    AspectRatioSupportSettings settings;
    CHECK( settings.automaticAspectRatio );
    CHECK( Near( settings.aspectRatio, wideAspect ) );
    CHECK( settings.world );
    CHECK( settings.fovMode == 4 );
    CHECK( Near( settings.fov, 78.0f ) );
    CHECK( settings.bonusGame );
    CHECK( settings.hud );
    CHECK( settings.menus );
    CHECK( settings.cursor );
    CHECK( settings.movies );
    CHECK( settings.movieLetterboxColour == 0xFF000000u );
    LetterboxSettings letterbox;
    CHECK( Near( letterbox.aspectRatio, baseAspect ) );
    CHECK( letterbox.colour == 0xFF000000u );

    settings.automaticAspectRatio = false;
    settings.aspectRatio = baseAspect;
    CHECK( Near( AspectRatioSupportHack::ResolveTargetAspect( settings, wideAspect ), baseAspect ) );
    settings.automaticAspectRatio = true;
    CHECK( Near( AspectRatioSupportHack::ResolveTargetAspect( settings, wideAspect ), wideAspect ) );
    CHECK( Near( AspectRatioSupportHack::ResolveTargetAspect( settings, 0.0f ), baseAspect ) );
    CHECK( Near( AspectRatioSupportHack::ResolveLayoutAspect( settings, true, letterbox,
                                      wideAspect ), baseAspect ) );
    CHECK( Near( AspectRatioSupportHack::ResolveLayoutAspect( settings, false, letterbox,
                                      wideAspect ), wideAspect ) );

    // FOV conversion and delta.
    const float fov78 = 78.0f * pi / 180.0f;
    CHECK( Near( AspectRatioSupportHack::ConvertFov( fov78, baseAspect, baseAspect ), fov78 ) );
    const float wideFov = AspectRatioSupportHack::ConvertFov( fov78, baseAspect, wideAspect );
    CHECK( wideFov > fov78 );
    CHECK( Near( AspectRatioSupportHack::ConvertFov( wideFov, wideAspect, baseAspect ), fov78 ) );
    CHECK( Near( AspectRatioSupportHack::FovDelta( 78.0f ), 0.0f ) );
    CHECK( Near( AspectRatioSupportHack::FovDelta( 90.0f ), 12.0f * pi / 180.0f ) );
    CHECK( Near( AspectRatioSupportHack::FovDelta( 60.0f ), -18.0f * pi / 180.0f ) );

    // Base FOV hook: delta, World, and modes 0..4.
    const float delta = AspectRatioSupportHack::FovDelta( 90.0f );
    const float baseFov = 1.0f;
    const float withDelta = baseFov + delta;
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, false, 4, delta ),
                 withDelta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, true, 0, delta ),
                 withDelta ) );
    const float convertedBase =
        AspectRatioSupportHack::ConvertFov( withDelta, baseAspect, wideAspect );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, true, 1, delta ),
                 convertedBase ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, true, 2, delta ),
                 convertedBase ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, 1.0f, true, 2, delta ),
                 withDelta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, 1.0f, true, 3, delta ),
                 AspectRatioSupportHack::ConvertFov( withDelta, baseAspect, 1.0f ) ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, true, 3, delta ),
                 withDelta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustBaseFov( baseFov, wideAspect, true, 4, delta ),
                 0.5f * ( withDelta + convertedBase ) ) );

    // Camera FOV hook. Mode 4 is managed by the per-camera map in-engine and
    // the standalone helper follows the unmanaged baseline.
    const float cameraFov = 1.5f;
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, false, 1, delta ),
                 cameraFov - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, true, 0, delta ),
                 cameraFov - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, true, 1, delta ),
                 AspectRatioSupportHack::ConvertFov( cameraFov, wideAspect, baseAspect ) - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, true, 2, delta ),
                 AspectRatioSupportHack::ConvertFov( cameraFov, wideAspect, baseAspect ) - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, 1.0f, true, 2, delta ),
                 cameraFov - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, 1.0f, true, 3, delta ),
                 AspectRatioSupportHack::ConvertFov( cameraFov, 1.0f, baseAspect ) - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, true, 3, delta ),
                 cameraFov - delta ) );
    CHECK( Near( AspectRatioSupportHack::AdjustCameraFov( cameraFov, wideAspect, true, 4, delta ),
                 cameraFov - delta ) );

    // Special camera shapes keep their authored FOV.
    CHECK( AspectRatioSupportHack::ShouldAdjustCameraFov( "FollowCam" ) );
    CHECK( AspectRatioSupportHack::ShouldAdjustCameraFov( NULL ) );
    CHECK( !AspectRatioSupportHack::ShouldAdjustCameraFov( "IrisCameraShape" ) );
    CHECK( !AspectRatioSupportHack::ShouldAdjustCameraFov( "iriscamerashape" ) );
    CHECK( !AspectRatioSupportHack::ShouldAdjustCameraFov(
        "loading_screen_cameraShape" ) );

    // Front-end scale factors (selectors 0, 1 and 2).
    float scaleX = 0.0f;
    float scaleY = 0.0f;
    AspectRatioSupportHack::ComputeFeScale( wideAspect, baseAspect, 1, scaleX, scaleY );
    CHECK( Near( scaleX, wideAspect / baseAspect ) );
    CHECK( Near( scaleY, 1.0f ) );
    AspectRatioSupportHack::ComputeFeScale( wideAspect, baseAspect, 2, scaleX, scaleY );
    CHECK( Near( scaleX, wideAspect / baseAspect ) );
    CHECK( Near( scaleY, 1.0f ) );
    AspectRatioSupportHack::ComputeFeScale( baseAspect, wideAspect, 2, scaleX, scaleY );
    CHECK( Near( scaleX, 1.0f ) );
    CHECK( Near( scaleY, wideAspect / baseAspect ) );
    AspectRatioSupportHack::ComputeFeScale( wideAspect, baseAspect, 0, scaleX, scaleY );
    CHECK( Near( scaleX, 1.0f ) );
    CHECK( Near( scaleY, baseAspect / wideAspect ) );
    AspectRatioSupportHack::ComputeFeScale( baseAspect, wideAspect, 0, scaleX, scaleY );
    CHECK( Near( scaleX, baseAspect / wideAspect ) );
    CHECK( Near( scaleY, 1.0f ) );
    AspectRatioSupportHack::ComputeFeScale( wideAspect, baseAspect, 99, scaleX, scaleY );
    CHECK( Near( scaleX, 1.0f ) );
    CHECK( Near( scaleY, 1.0f ) );

    // Movie scale and letterbox rectangle placement/truncation.
    CHECK( Near( AspectRatioSupportHack::ComputeMovieScale( 1920, 1080, baseAspect, wideAspect,
                                    true ), wideAspect / baseAspect ) );
    CHECK( Near( AspectRatioSupportHack::ComputeMovieScale( 1920, 1080, baseAspect, wideAspect,
                                    false ), 1.0f ) );
    const AspectRatioSupportHack::LetterboxRect centered =
        AspectRatioSupportHack::ComputeLetterboxRect( 1920, 1080, 1280, 720, 1.0f, true, true );
    CHECK( centered.x == 0 );
    CHECK( centered.y == 0 );
    CHECK( centered.width == 1280 );
    CHECK( centered.height == 720 );
    CHECK( Near( centered.scale, 1.5f ) );

    const AspectRatioSupportHack::LetterboxRect offset =
        AspectRatioSupportHack::ComputeLetterboxRect( 1000, 800, 400, 300, 1.0f, true, true );
    CHECK( offset.x == 0 );
    CHECK( offset.y == 25 );
    CHECK( Near( offset.scale, 2.5f ) );

    const AspectRatioSupportHack::LetterboxRect fitRect =
        AspectRatioSupportHack::ComputeLetterboxRect( 1000, 800, 1000, 1000, 1.0f, true, true );
    CHECK( Near( fitRect.scale, 0.8f ) );
    CHECK( fitRect.x == 100 );
    CHECK( fitRect.y == 0 );

    const AspectRatioSupportHack::LetterboxRect noFitRect =
        AspectRatioSupportHack::ComputeLetterboxRect( 1000, 800, 1000, 1000, 1.0f, false, true );
    CHECK( Near( noFitRect.scale, 1.0f ) );
    CHECK( noFitRect.x == 0 );
    CHECK( noFitRect.y == -100 );

    const AspectRatioSupportHack::LetterboxRect noUpdate =
        AspectRatioSupportHack::ComputeLetterboxRect( 1920, 1080, 1280, 720, 1.0f, true, false );
    CHECK( noUpdate.x == 0 );
    CHECK( noUpdate.y == 0 );
    CHECK( Near( noUpdate.scale, 1.5f ) );
    CHECK( noUpdate.width == 1280 && noUpdate.height == 720 );

    // Centered aspect-fit area used by the Letterbox hack and movie layout.
    const AspectRatioSupportHack::LetterboxRect fitWide =
        AspectRatioSupportHack::ComputeAspectFitRect(
            1920, 1080, baseAspect );
    CHECK( fitWide.x == 240 && fitWide.y == 0 );
    CHECK( fitWide.width == 1440 && fitWide.height == 1080 );
    const AspectRatioSupportHack::LetterboxRect fitTall =
        AspectRatioSupportHack::ComputeAspectFitRect(
            1024, 768, wideAspect );
    CHECK( fitTall.x == 0 && fitTall.y == 96 );
    CHECK( fitTall.width == 1024 && fitTall.height == 576 );
    const AspectRatioSupportHack::LetterboxRect fitSame =
        AspectRatioSupportHack::ComputeAspectFitRect(
            1280, 720, wideAspect );
    CHECK( fitSame.x == 0 && fitSame.y == 0 );
    CHECK( fitSame.width == 1280 && fitSame.height == 720 );
    const AspectRatioSupportHack::LetterboxRect fitInvalid =
        AspectRatioSupportHack::ComputeAspectFitRect( 0, 1080, baseAspect );
    CHECK( fitInvalid.width == 0 && fitInvalid.height == 0 );

    // Settings, explicit toggles, option overrides and cache invalidation.
    const std::string dir = MakeTempDir();
    CHECK( !dir.empty() );
    if( !dir.empty() )
    {
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        const std::string settingsPath = dir + "/ModLoader.ini";
        CHECK( manager.LoadModSettings( settingsPath ) );

        CHECK( !AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );
        AspectRatioSupportSettings defaults =
            AspectRatioSupportHack::GetSettings();
        CHECK( defaults.automaticAspectRatio );
        CHECK( Near( defaults.aspectRatio, wideAspect ) );
        CHECK( defaults.world );
        CHECK( defaults.fovMode == 4 );
        CHECK( Near( defaults.fov, 78.0f ) );
        CHECK( defaults.bonusGame );
        CHECK( defaults.hud && defaults.menus && defaults.cursor &&
               defaults.movies );
        CHECK( defaults.movieLetterboxColour == 0xFF000000u );
        LetterboxSettings letterboxDefaults =
            AspectRatioSupportHack::GetLetterboxSettings();
        CHECK( Near( letterboxDefaults.aspectRatio, baseAspect ) );
        CHECK( letterboxDefaults.colour == 0xFF000000u );
        // Runtime helpers stay on the baseline while the hack is disabled.
        CHECK( Near( AspectRatioSupportHack::GetWorldAspect(
                         baseAspect, wideAspect ), baseAspect ) );
        CHECK( Near( AspectRatioSupportHack::GetWorldFov(
                         baseFov, wideAspect ), baseFov ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( true ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( false ) );
        float feX = 1.0f;
        float feY = 1.0f;
        CHECK( !AspectRatioSupportHack::GetFeScale(
                  baseAspect, wideAspect, false, feX, feY ) );
        CHECK( Near( feX, 1.0f ) && Near( feY, 1.0f ) );
        float cursorX = 1.0f;
        float cursorY = 1.0f;
        float coinX = 1.0f;
        float coinY = 1.0f;
        CHECK( !AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) && Near( cursorY, 1.0f ) );
        CHECK( !AspectRatioSupportHack::GetHudCoinScale(
                  wideAspect, wideAspect, coinX, coinY ) );
        CHECK( Near( coinX, 1.0f ) && Near( coinY, 1.0f ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Foreground" ) );

        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, true ) );
        CHECK( AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( Near( AspectRatioSupportHack::GetWorldAspect(
                         1.0f, wideAspect ), wideAspect ) );
        CHECK( Near( AspectRatioSupportHack::GetWorldFov(
                         baseFov, wideAspect ),
                      AspectRatioSupportHack::AdjustBaseFov(
                         baseFov, wideAspect, true, 4, 0.0f ) ) );
        CHECK( AspectRatioSupportHack::IsFeCategoryEnabled( true ) );
        CHECK( AspectRatioSupportHack::IsFeCategoryEnabled( false ) );
        CHECK( AspectRatioSupportHack::GetFeScale(
                  baseAspect, wideAspect, false, feX, feY ) );
        CHECK( Near( feX, baseAspect / wideAspect ) );
        CHECK( Near( feY, 1.0f ) );
        // The 3D HUD coin follows the HUD canvas fit and compensates the
        // orthographic camera aspect. At 20:9 on a 16:9 orthographic camera
        // both axes produce the same physical size as the 4:3 layout.
        CHECK( AspectRatioSupportHack::GetHudCoinScale(
                  wideAspect, wideAspect, coinX, coinY ) );
        CHECK( Near( coinX, baseAspect / wideAspect ) );
        CHECK( Near( coinY, baseAspect / wideAspect ) );
        const float superWideAspect = 20.0f / 9.0f;
        CHECK( AspectRatioSupportHack::GetHudCoinScale(
                  wideAspect, superWideAspect, coinX, coinY ) );
        CHECK( Near( coinX, baseAspect / superWideAspect ) );
        CHECK( Near( coinY, baseAspect / wideAspect ) );
        CHECK( Near( coinX * superWideAspect,
                     coinY * wideAspect ) );
        CHECK( AspectRatioSupportHack::GetHudCoinScale(
                  baseAspect, superWideAspect, coinX, coinY ) );
        CHECK( Near( coinX, baseAspect / superWideAspect ) );
        CHECK( Near( coinY, 1.0f ) );
        CHECK( AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, baseAspect / wideAspect ) );
        CHECK( Near( cursorY, 1.0f ) );
        CHECK( Near( feX, cursorX ) && Near( feY, cursorY ) );
        CHECK( AspectRatioSupportHack::IsBonusGameEnabled() );
        // Narrower targets letterbox vertically instead.
        CHECK( AspectRatioSupportHack::GetCursorScale(
                  4.0f / 3.0f, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) );
        CHECK( Near( cursorY, 1.0f ) );
        CHECK( AspectRatioSupportHack::GetCursorScale(
                  5.0f / 4.0f, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) );
        CHECK( Near( cursorY, ( 5.0f / 4.0f ) / baseAspect ) );
        // Cursor switch disables the cursor scaling while the rest remains.
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Cursor", "0" ) );
        CHECK( !AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) && Near( cursorY, 1.0f ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Cursor", "1" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "BonusGame", "0" ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "World", "0" ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "BonusGame", "1" ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "World", "1" ) );
        CHECK( AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "Hud.pag", "Foreground" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Foreground" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Overlay" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "GameSettings" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "MissionLoad.pag", "Background" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "Other.pag", "Newspaper" ) );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "CreditsBgd.pag", "Foreground" ) );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Background" ) );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Bogus" ) );

        // HUD and Menus switches are independent.
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUD", "0" ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( true ) );
        CHECK( AspectRatioSupportHack::IsFeCategoryEnabled( false ) );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "Hud.pag", "Foreground" ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Foreground" ) );
        CHECK( !AspectRatioSupportHack::GetFeScale(
                  baseAspect, wideAspect, true, feX, feY ) );
        CHECK( !AspectRatioSupportHack::GetHudCoinScale(
                  wideAspect, wideAspect, coinX, coinY ) );
        CHECK( Near( coinX, 1.0f ) && Near( coinY, 1.0f ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUD", "1" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Menus", "0" ) );
        CHECK( AspectRatioSupportHack::IsFeCategoryEnabled( true ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( false ) );
        CHECK( AspectRatioSupportHack::ShouldScaleFeElement(
                  "Hud.pag", "Foreground" ) );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Foreground" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Menus", "1" ) );
        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::Letterbox, true ) );
        CHECK( AspectRatioSupportHack::IsLetterboxEnabled() );

        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "AutomaticAspectRatio", "false" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "AspectRatio", "21:9" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "World", "0" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "FOVMode", "2" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "FOV", "90" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "BonusGame", "false" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "HUD", "0" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Menus", "off" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Cursor", "no" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Movies", "0" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "MovieLetterboxColour",
            "#FF00FF00" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::Letterbox, "AspectRatio", "16:10" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::Letterbox, "Colour", "0xFFFF0000" ) );

        AspectRatioSupportSettings configured =
            AspectRatioSupportHack::GetSettings();
        CHECK( !configured.automaticAspectRatio );
        CHECK( Near( configured.aspectRatio, 21.0f / 9.0f ) );
        CHECK( !configured.world );
        CHECK( configured.fovMode == 2 );
        CHECK( Near( configured.fov, 90.0f ) );
        CHECK( Near( configured.fovDelta, AspectRatioSupportHack::FovDelta( 90.0f ) ) );
        CHECK( !configured.bonusGame );
        CHECK( !configured.hud );
        CHECK( !configured.menus );
        CHECK( !configured.cursor );
        CHECK( !configured.movies );
        CHECK( configured.movieLetterboxColour == 0xFF00FF00u );
        LetterboxSettings letterboxConfigured =
            AspectRatioSupportHack::GetLetterboxSettings();
        CHECK( Near( letterboxConfigured.aspectRatio, 1.6f ) );
        CHECK( letterboxConfigured.colour == 0xFFFF0000u );

        // Runtime helpers use the active Letterbox aspect when present and
        // the AspectRatioSupport FOV settings (World off keeps only delta).
        CHECK( Near( AspectRatioSupportHack::GetWorldAspect(
                         1.0f, wideAspect ), 1.6f ) );
        CHECK( Near( AspectRatioSupportHack::GetWorldFov(
                         baseFov, 1.6f ),
                      baseFov + delta ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( true ) );
        CHECK( !AspectRatioSupportHack::IsFeCategoryEnabled( false ) );
        CHECK( !AspectRatioSupportHack::GetFeScale(
                  baseAspect, wideAspect, true, feX, feY ) );
        CHECK( Near( feX, 1.0f ) && Near( feY, 1.0f ) );
        CHECK( !AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) && Near( cursorY, 1.0f ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Cursor", "1" ) );
        // Cursor option follows the active Letterbox aspect (16:10).
        CHECK( AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, baseAspect / 1.6f ) );
        CHECK( Near( cursorY, 1.0f ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "Cursor", "no" ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( !AspectRatioSupportHack::ShouldScaleFeElement(
                  "MainMenu.pag", "Foreground" ) );

        // Invalid values fall back to the metadata defaults.
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "AspectRatio", "bogus" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "FOVMode", "99" ) );
        CHECK( manager.SetBuiltinHackOption(
            ModHackIds::AspectRatioSupport, "FOV", "nan" ) );
        AspectRatioSupportSettings fallback =
            AspectRatioSupportHack::GetSettings();
        CHECK( Near( fallback.aspectRatio, wideAspect ) );
        CHECK( fallback.fovMode == 4 ); // clamped to 0..4
        CHECK( Near( fallback.fov, 78.0f ) );

        // Letterbox requires AspectRatioSupport; disabling the latter stops
        // both behaviors and re-enabling restores the persisted options.
        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, false ) );
        CHECK( !AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( Near( AspectRatioSupportHack::GetWorldAspect(
                         baseAspect, wideAspect ), baseAspect ) );
        CHECK( Near( AspectRatioSupportHack::GetWorldFov(
                         baseFov, wideAspect ), baseFov ) );
        CHECK( !AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) && Near( cursorY, 1.0f ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, true ) );
        CHECK( AspectRatioSupportHack::IsEnabled() );
        CHECK( AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( !AspectRatioSupportHack::GetCursorScale(
                  wideAspect, cursorX, cursorY ) );
        CHECK( Near( cursorX, 1.0f ) && Near( cursorY, 1.0f ) );
        CHECK( !AspectRatioSupportHack::IsBonusGameEnabled() );
        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::Letterbox, false ) );
        CHECK( AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( Near( AspectRatioSupportHack::GetWorldAspect(
                         1.0f, 2.0f ), wideAspect ) );
        CHECK( Near( AspectRatioSupportHack::GetWorldFov(
                         baseFov, wideAspect ), baseFov ) );

        // Mod requests also enable the feature without a user toggle, and
        // transitive RequiredHack (OptionalHack=Letterbox -> AspectRatioSupport)
        // activates both.
        const std::string modsDir = dir + "/mods";
#if defined( _WIN32 )
        _mkdir( modsDir.c_str() );
#else
        mkdir( modsDir.c_str(), 0700 );
#endif
        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{
            "Meta.ini",
            "[Miscellaneous]\nTitle=Requires Aspect\n"
            "RequiredHack=AspectRatioSupport\n" } );
        CHECK( writer.Write( modsDir + "/requires_aspect.lmlm", files ) );
        files.clear();
        files.push_back( ArchiveFile{
            "Meta.ini",
            "[Miscellaneous]\nTitle=Optional Letterbox\n"
            "OptionalHack=Letterbox\n" } );
        CHECK( writer.Write( modsDir + "/optional_letterbox.lmlm", files ) );

        CHECK( manager.SetBuiltinHackEnabled(
            ModHackIds::AspectRatioSupport, false ) );
        CHECK( manager.SetBuiltinHackEnabled( ModHackIds::Letterbox, false ) );
        CHECK( !AspectRatioSupportHack::IsEnabled() );

        manager.SetModsDirectory( modsDir );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "requires_aspect.lmlm", true ) );
        CHECK( AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( manager.SetModEnabled( "requires_aspect.lmlm", false ) );
        CHECK( !AspectRatioSupportHack::IsEnabled() );

        CHECK( manager.SetModEnabled( "optional_letterbox.lmlm", true ) );
        CHECK( AspectRatioSupportHack::IsEnabled() );
        CHECK( AspectRatioSupportHack::IsLetterboxEnabled() );
        CHECK( manager.SetModEnabled( "optional_letterbox.lmlm", false ) );
        CHECK( !AspectRatioSupportHack::IsEnabled() );
        CHECK( !AspectRatioSupportHack::IsLetterboxEnabled() );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        std::remove( ( modsDir + "/requires_aspect.lmlm" ).c_str() );
        std::remove( ( modsDir + "/optional_letterbox.lmlm" ).c_str() );
        RemoveDir( modsDir );
        std::remove( settingsPath.c_str() );
        RemoveDir( dir );
    }

    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
