#include <modhacks/hacks/AspectRatioSupportHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>
#include <FrameMath.h>

#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>

namespace
{
    const double kPi = 3.14159265358979323846;
    const float kBaseAspect = 4.0f / 3.0f;
    const float kDefaultFovDegrees = 78.0f;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    unsigned long long sSettingsRevision = ~0ull;
    bool sEnabled = false;
    bool sLetterboxEnabled = false;
    AspectRatioSupportSettings sSettings;
    LetterboxSettings sLetterboxSettings;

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

    std::string Trim( const std::string& text )
    {
        std::size_t begin = 0;
        while( begin < text.size() &&
               ( text[ begin ] == ' ' || text[ begin ] == '\t' ||
                 text[ begin ] == '\r' || text[ begin ] == '\n' ) )
        {
            ++begin;
        }
        std::size_t end = text.size();
        while( end > begin &&
               ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                 text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
        {
            --end;
        }
        return text.substr( begin, end - begin );
    }

    std::string LowerTrim( const std::string& text )
    {
        std::string result = Trim( text );
        for( std::size_t i = 0; i < result.size(); ++i )
        {
            char c = result[ i ];
            if( c >= 'A' && c <= 'Z' )
            {
                c = static_cast< char >( c - 'A' + 'a' );
            }
            result[ i ] = c;
        }
        return result;
    }

    bool ParseBool( const std::string& raw, bool& value )
    {
        const std::string lower = LowerTrim( raw );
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

    bool ReadBoolOption( const char* id, const char* key, bool fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
        {
            return fallback;
        }
        bool value = fallback;
        if( ParseBool( raw, value ) )
        {
            return value;
        }
        char* end = NULL;
        const long parsed = std::strtol( raw.c_str(), &end, 10 );
        if( end != raw.c_str() && *end == '\0' )
        {
            return parsed != 0;
        }
        return fallback;
    }

    bool ParseIntStrict( const std::string& raw, int& value )
    {
        const std::string trimmed = Trim( raw );
        if( trimmed.empty() )
        {
            return false;
        }
        char* end = NULL;
        const long parsed = std::strtol( trimmed.c_str(), &end, 10 );
        if( end == trimmed.c_str() || *end != '\0' ||
            parsed < -1000000L || parsed > 1000000L )
        {
            return false;
        }
        value = static_cast< int >( parsed );
        return true;
    }

    int ReadIntOption( const char* id, const char* key, int fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
        {
            return fallback;
        }
        int value = fallback;
        return ParseIntStrict( raw, value ) ? value : fallback;
    }

    float ReadFloatOption( const char* id, const char* key, float fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
        {
            return fallback;
        }
        const std::string trimmed = Trim( raw );
        if( trimmed.empty() )
        {
            return fallback;
        }
        char* end = NULL;
        const double parsed = std::strtod( trimmed.c_str(), &end );
        if( end == trimmed.c_str() || *end != '\0' ||
            !std::isfinite( parsed ) )
        {
            return fallback;
        }
        return static_cast< float >( parsed );
    }

    float ParseAspectOr( const std::string& raw, float fallback )
    {
        float aspect = fallback;
        return AspectRatioSupportHack::ParseAspectRatio( raw, aspect )
            ? aspect
            : fallback;
    }

    float ReadAspectOption( const char* id, const char* key, float fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
        {
            return fallback;
        }
        return ParseAspectOr( raw, fallback );
    }

    unsigned int ParseColourOption( const char* id, const char* key,
                                    unsigned int fallback )
    {
        std::string raw;
        if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
        {
            return fallback;
        }
        const std::string lower = LowerTrim( raw );
        if( lower == "white" )
        {
            return 0xFFFFFFFFu;
        }
        if( lower == "black" )
        {
            return 0xFF000000u;
        }
        if( lower == "gray" || lower == "grey" )
        {
            return 0xFF808080u;
        }
        return MobileModLoader::FrameMath::ParseColourArgb( raw, fallback );
    }

    bool IsAspectValid( float aspect )
    {
        return std::isfinite( aspect ) && aspect > 0.0f;
    }

    bool IsHackRequestedOrRequired( const char* id )
    {
        return MobileModLoader::IsHackRequestedByEnabledMod( id ) ||
               MobileModLoader::IsHackRequiredByEnabledMod( id );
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

        // AspectRatioSupport is opt-in: unlike metadata Enabled=1, the port
        // keeps it off unless explicitly toggled or requested by an enabled
        // mod. Letterbox also honors its RequiredHack=AspectRatioSupport.
        sEnabled =
            MobileModLoader::IsBuiltinHackEnabled(
                ModHackIds::AspectRatioSupport, false ) ||
            IsHackRequestedOrRequired( ModHackIds::AspectRatioSupport );
        const bool letterboxOptedIn =
            MobileModLoader::IsBuiltinHackEnabled(
                ModHackIds::Letterbox, false ) ||
            IsHackRequestedOrRequired( ModHackIds::Letterbox );
        sLetterboxEnabled = sEnabled && letterboxOptedIn;

        AspectRatioSupportSettings settings;
        settings.automaticAspectRatio = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "AutomaticAspectRatio", true );
        settings.aspectRatio = ReadAspectOption(
            ModHackIds::AspectRatioSupport, "AspectRatio", 16.0f / 9.0f );
        settings.world = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "World", true );
        settings.fovMode = ClampInt(
            ReadIntOption( ModHackIds::AspectRatioSupport, "FOVMode", 4 ),
            0, 4 );
        settings.fov = ClampFloat(
            ReadFloatOption( ModHackIds::AspectRatioSupport, "FOV",
                             kDefaultFovDegrees ),
            1.0f, 179.0f );
        settings.fovDelta =
            AspectRatioSupportHack::FovDelta( settings.fov );
        settings.bonusGame = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "BonusGame", true );
        settings.hud = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "HUD", true );
        settings.menus = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "Menus", true );
        settings.cursor = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "Cursor", true );
        settings.movies = ReadBoolOption(
            ModHackIds::AspectRatioSupport, "Movies", true );
        settings.movieLetterboxColour = ParseColourOption(
            ModHackIds::AspectRatioSupport, "MovieLetterboxColour",
            0xFF000000u );
        sSettings = settings;

        LetterboxSettings letterbox;
        letterbox.aspectRatio = ReadAspectOption(
            ModHackIds::Letterbox, "AspectRatio", 4.0f / 3.0f );
        letterbox.colour = ParseColourOption(
            ModHackIds::Letterbox, "Colour", 0xFF000000u );
        sLetterboxSettings = letterbox;
    }
}

AspectRatioSupportSettings::AspectRatioSupportSettings()
    : automaticAspectRatio( true ),
      aspectRatio( 16.0f / 9.0f ),
      world( true ),
      fovMode( 4 ),
      fov( 78.0f ),
      fovDelta( 0.0f ),
      bonusGame( true ),
      hud( true ),
      menus( true ),
      cursor( true ),
      movies( true ),
      movieLetterboxColour( 0xFF000000u )
{
}

LetterboxSettings::LetterboxSettings()
    : aspectRatio( 4.0f / 3.0f ),
      colour( 0xFF000000u )
{
}

bool AspectRatioSupportHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

AspectRatioSupportSettings AspectRatioSupportHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

bool AspectRatioSupportHack::IsLetterboxEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sLetterboxEnabled;
}

LetterboxSettings AspectRatioSupportHack::GetLetterboxSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sLetterboxSettings;
}

float AspectRatioSupportHack::GetWorldAspect( float fallbackAspect,
                                              float automaticAspect )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled )
    {
        return fallbackAspect;
    }
    return ResolveLayoutAspect( sSettings, sLetterboxEnabled,
                                sLetterboxSettings, automaticAspect );
}

float AspectRatioSupportHack::GetWorldFov( float baseFov, float aspect )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled )
    {
        return baseFov;
    }
    return AdjustBaseFov( baseFov, aspect, sSettings.world,
                          sSettings.fovMode, sSettings.fovDelta );
}

bool AspectRatioSupportHack::IsFeCategoryEnabled( bool isHud )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled && ( isHud ? sSettings.hud : sSettings.menus );
}

bool AspectRatioSupportHack::GetFeScale( float designAspect,
                                         float automaticAspect, bool isHud,
                                         float& scaleX, float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled || !( isHud ? sSettings.hud : sSettings.menus ) )
    {
        return false;
    }
    const float targetAspect = ResolveLayoutAspect(
        sSettings, sLetterboxEnabled, sLetterboxSettings, automaticAspect );
    ComputeFeScale( designAspect, targetAspect, 0, scaleX, scaleY );
    return true;
}

bool AspectRatioSupportHack::GetHudCoinScale( float cameraAspect,
                                               float automaticAspect,
                                               float& scaleX, float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled || !sSettings.hud )
    {
        return false;
    }
    const float targetAspect = ResolveLayoutAspect(
        sSettings, sLetterboxEnabled, sLetterboxSettings, automaticAspect );
    float layerX = 1.0f;
    float layerY = 1.0f;
    ComputeFeScale( kBaseAspect, targetAspect, 0, layerX, layerY );
    const float camera =
        ( std::isfinite( cameraAspect ) && cameraAspect > 0.0f )
            ? cameraAspect
            : kBaseAspect;
    // The orthographic HUD projection maps screen X with the framebuffer
    // width and Y with the camera aspect. Scale X with the HUD canvas fit
    // and Y by the layer factor adjusted to the 4:3 reference camera aspect.
    scaleX = layerX;
    scaleY = layerY * ( kBaseAspect / camera );
    return true;
}

bool AspectRatioSupportHack::GetCursorScale( float automaticAspect,
                                             float& scaleX, float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled || !sSettings.cursor )
    {
        return false;
    }
    const float targetAspect = ResolveLayoutAspect(
        sSettings, sLetterboxEnabled, sLetterboxSettings, automaticAspect );
    ComputeFeScale( 4.0f / 3.0f, targetAspect, 0, scaleX, scaleY );
    return true;
}

bool AspectRatioSupportHack::IsBonusGameEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled && sSettings.world && sSettings.bonusGame;
}

bool AspectRatioSupportHack::ShouldScaleFeElement( const char* pageName,
                                                   const char* elementName )
{
    const std::string page = LowerTrim( pageName != NULL ? pageName : "" );
    const std::string element =
        LowerTrim( elementName != NULL ? elementName : "" );
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sEnabled )
    {
        return false;
    }

    const bool hudPage = page == "hud.pag" || page == "hud";
    if( hudPage )
    {
        if( !sSettings.hud )
        {
            return false;
        }
    }
    else if( !sSettings.menus )
    {
        return false;
    }

    if( page == "creditsbgd.pag" || page == "creditsbgd" )
    {
        return false;
    }
    if( element == "foreground" || element == "overlay" ||
        element == "gamesettings" || element == "charactercontrols" ||
        element == "vehiclecontrols" || element == "viewmission" ||
        element == "viewskin" || element == "viewvehicle" ||
        element == "viewcard" || element == "card" ||
        element == "newspaper" )
    {
        return true;
    }
    if( element == "background" &&
        ( page == "missionload.pag" || page == "missionload" ) )
    {
        return true;
    }
    return false;
}

bool AspectRatioSupportHack::ShouldAdjustCameraFov( const char* cameraName )
{
    if( cameraName == NULL || cameraName[ 0 ] == '\0' )
    {
        return true;
    }
    const std::string lower = LowerTrim( cameraName );
    return lower != "iriscamerashape" &&
           lower != "loading_screen_camerashape";
}

bool AspectRatioSupportHack::ParseAspectRatio( const std::string& text,
                                               float& aspect )
{
    const std::string trimmed = Trim( text );
    if( trimmed.empty() )
    {
        return false;
    }

    std::size_t separator = trimmed.find( ':' );
    if( separator == std::string::npos )
    {
        separator = trimmed.find( '/' );
    }
    if( separator == std::string::npos )
    {
        separator = trimmed.find( 'x' );
    }
    if( separator == std::string::npos )
    {
        separator = trimmed.find( 'X' );
    }

    if( separator != std::string::npos )
    {
        const std::string leftText = Trim( trimmed.substr( 0, separator ) );
        const std::string rightText =
            Trim( trimmed.substr( separator + 1 ) );
        if( leftText.empty() || rightText.empty() )
        {
            return false;
        }
        char* leftEnd = NULL;
        char* rightEnd = NULL;
        const double left = std::strtod( leftText.c_str(), &leftEnd );
        const double right = std::strtod( rightText.c_str(), &rightEnd );
        if( leftEnd == leftText.c_str() || *leftEnd != '\0' ||
            rightEnd == rightText.c_str() || *rightEnd != '\0' ||
            !std::isfinite( left ) || !std::isfinite( right ) ||
            left <= 0.0 || right <= 0.0 )
        {
            return false;
        }
        const double ratio = left / right;
        if( !std::isfinite( ratio ) || ratio <= 0.0 )
        {
            return false;
        }
        aspect = static_cast< float >( ratio );
        return true;
    }

    char* end = NULL;
    const double ratio = std::strtod( trimmed.c_str(), &end );
    if( end == trimmed.c_str() || *end != '\0' ||
        !std::isfinite( ratio ) || ratio <= 0.0 )
    {
        return false;
    }
    aspect = static_cast< float >( ratio );
    return true;
}

float AspectRatioSupportHack::ResolveTargetAspect(
    const AspectRatioSupportSettings& settings, float automaticAspect )
{
    if( !settings.automaticAspectRatio )
    {
        return IsAspectValid( settings.aspectRatio )
            ? settings.aspectRatio
            : 16.0f / 9.0f;
    }
    if( IsAspectValid( automaticAspect ) )
    {
        return automaticAspect;
    }
    return kBaseAspect;
}

float AspectRatioSupportHack::ResolveLayoutAspect(
    const AspectRatioSupportSettings& settings, bool letterboxEnabled,
    const LetterboxSettings& letterbox, float automaticAspect )
{
    if( letterboxEnabled && IsAspectValid( letterbox.aspectRatio ) )
    {
        return letterbox.aspectRatio;
    }
    return ResolveTargetAspect( settings, automaticAspect );
}

float AspectRatioSupportHack::ConvertFov( float fov, float fromAspect,
                                          float toAspect )
{
    const double half = 0.5 * static_cast< double >( fov );
    const double ratio =
        static_cast< double >( toAspect ) /
        static_cast< double >( fromAspect );
    const double converted = 2.0 * std::atan( ratio * std::tan( half ) );
    return static_cast< float >( converted );
}

float AspectRatioSupportHack::FovDelta( float fovDegrees )
{
    return static_cast< float >(
        ( static_cast< double >( fovDegrees ) - 78.0 ) /
        180.0 * kPi );
}

float AspectRatioSupportHack::AdjustBaseFov( float baseFov,
                                              float cameraAspect,
                                              bool world, int fovMode,
                                              float fovDelta )
{
    const float x = baseFov + fovDelta;
    if( !world || fovMode == 0 )
    {
        return x;
    }
    if( fovMode == 2 )
    {
        // Fit: convert only when the display is at least 4:3 wide (or the
        // comparison is unordered, matching the launcher).
        if( !( cameraAspect < kBaseAspect ) )
        {
            return ConvertFov( x, kBaseAspect, cameraAspect );
        }
        return x;
    }
    if( fovMode == 3 )
    {
        // Zoom: convert only when the display is at most 4:3 wide.
        if( !( cameraAspect > kBaseAspect ) )
        {
            return ConvertFov( x, kBaseAspect, cameraAspect );
        }
        return x;
    }
    const float converted = ConvertFov( x, kBaseAspect, cameraAspect );
    if( fovMode == 4 )
    {
        return 0.5f * ( x + converted );
    }
    // Mode 1 Lock Vertical and unknown modes use the converted FOV.
    return converted;
}

float AspectRatioSupportHack::AdjustCameraFov( float cameraFov,
                                                float cameraAspect,
                                                bool world, int fovMode,
                                                float fovDelta )
{
    if( fovMode == 4 )
    {
        // The engine hook uses the per-camera managed FOV for mode 4.
        return cameraFov - fovDelta;
    }
    if( !world || fovMode == 0 )
    {
        return cameraFov - fovDelta;
    }
    if( fovMode == 2 )
    {
        if( !( cameraAspect < kBaseAspect ) )
        {
            return ConvertFov( cameraFov, cameraAspect, kBaseAspect ) -
                   fovDelta;
        }
        return cameraFov - fovDelta;
    }
    if( fovMode == 3 )
    {
        if( !( cameraAspect > kBaseAspect ) )
        {
            return ConvertFov( cameraFov, cameraAspect, kBaseAspect ) -
                   fovDelta;
        }
        return cameraFov - fovDelta;
    }
    return ConvertFov( cameraFov, cameraAspect, kBaseAspect ) - fovDelta;
}

void AspectRatioSupportHack::ComputeFeScale( float aspect, float cachedAspect,
                                              int selector, float& outX,
                                              float& outY )
{
    outX = 1.0f;
    outY = 1.0f;
    if( selector == 1 )
    {
        outX = aspect / cachedAspect;
        outY = 1.0f;
        return;
    }
    if( selector == 2 )
    {
        if( !( aspect < cachedAspect ) )
        {
            outX = aspect / cachedAspect;
            outY = 1.0f;
        }
        else
        {
            outX = 1.0f;
            outY = cachedAspect / aspect;
        }
        return;
    }
    if( selector == 0 )
    {
        if( aspect > cachedAspect )
        {
            outX = 1.0f;
            outY = cachedAspect / aspect;
        }
        else
        {
            outX = aspect / cachedAspect;
            outY = 1.0f;
        }
    }
}

float AspectRatioSupportHack::ComputeMovieScale( int viewportWidth,
                                                  int viewportHeight,
                                                  float cachedAspect,
                                                  float automaticAspect,
                                                  bool movies )
{
    if( viewportWidth <= 0 || viewportHeight <= 0 )
    {
        return 0.0f;
    }
    const float viewportAspect =
        static_cast< float >( viewportWidth ) /
        static_cast< float >( viewportHeight );
    const float aspect = movies ? cachedAspect : automaticAspect;
    return viewportAspect / aspect;
}

AspectRatioSupportHack::LetterboxRect
AspectRatioSupportHack::ComputeLetterboxRect( int viewportWidth,
                                                int viewportHeight,
                                                int rectWidth, int rectHeight,
                                                float movieScale, bool movies,
                                                bool updatePosition )
{
    LetterboxRect result;
    result.width = rectWidth;
    result.height = rectHeight;
    if( viewportWidth <= 0 || viewportHeight <= 0 ||
        rectWidth <= 0 || rectHeight <= 0 ||
        !std::isfinite( movieScale ) || movieScale <= 0.0f )
    {
        return result;
    }

    float scale = static_cast< float >( viewportWidth ) /
                  ( static_cast< float >( rectWidth ) * movieScale );
    if( movies )
    {
        const float fit = static_cast< float >( viewportHeight ) /
                          static_cast< float >( rectHeight );
        // Matches the launcher's comisd branch (unordered takes fit too).
        if( !( fit > scale ) )
        {
            scale = fit;
        }
    }
    result.scale = scale;

    if( updatePosition )
    {
        const double halfWidth = 0.5 *
            static_cast< double >( rectWidth ) *
            static_cast< double >( scale ) *
            static_cast< double >( movieScale );
        const double halfHeight = 0.5 *
            static_cast< double >( rectHeight ) *
            static_cast< double >( scale );
        result.x = ( viewportWidth >> 1 ) -
                   static_cast< int >( halfWidth );
        result.y = ( viewportHeight >> 1 ) -
                   static_cast< int >( halfHeight );
    }
    return result;
}

AspectRatioSupportHack::LetterboxRect
AspectRatioSupportHack::ComputeAspectFitRect( int viewportWidth,
                                               int viewportHeight,
                                               float aspect )
{
    LetterboxRect result;
    if( viewportWidth <= 0 || viewportHeight <= 0 ||
        !std::isfinite( aspect ) || aspect <= 0.0f )
    {
        return result;
    }
    const float viewportAspect = static_cast< float >( viewportWidth ) /
                                 static_cast< float >( viewportHeight );
    int width = viewportWidth;
    int height = viewportHeight;
    if( aspect < viewportAspect )
    {
        width = static_cast< int >(
            static_cast< float >( viewportHeight ) * aspect + 0.5f );
        if( width < 1 )
        {
            width = 1;
        }
        if( width > viewportWidth )
        {
            width = viewportWidth;
        }
    }
    else if( aspect > viewportAspect )
    {
        height = static_cast< int >(
            static_cast< float >( viewportWidth ) / aspect + 0.5f );
        if( height < 1 )
        {
            height = 1;
        }
        if( height > viewportHeight )
        {
            height = viewportHeight;
        }
    }
    result.x = ( viewportWidth - width ) / 2;
    result.y = ( viewportHeight - height ) / 2;
    result.width = width;
    result.height = height;
    result.scale = 1.0f;
    return result;
}
