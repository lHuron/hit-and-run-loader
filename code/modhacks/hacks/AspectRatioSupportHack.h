#ifndef MODHACKS_ASPECTRATIOSUPPORTHACK_H
#define MODHACKS_ASPECTRATIOSUPPORTHACK_H

//=============================================================================
// Aspect Ratio Support hack and its companion Letterbox hack.
//
// Built-in launcher hacks (AspectRatioSupport / Letterbox). The feature is
// opt-in: it is active only when enabled from the Hacks tab or when an enabled
// mod requests/requires it through its metadata. When inactive, every helper
// and all engine call sites keep the port's baseline behavior.
//
// Settings live in ModLoader.ini [HackOptions] and mirror the launcher's
// ASPECTRATIOSUPPORT_META_INI / LETTERBOX_META_INI defaults. The math helpers
// below mirror the launcher's FOV conversion and front-end/movie layout
// formulas and are host-testable without the game, RAD or SDL.
//=============================================================================

#include <string>

struct AspectRatioSupportSettings
{
    AspectRatioSupportSettings();

    bool automaticAspectRatio; // AutomaticAspectRatio (default true)
    float aspectRatio;         // AspectRatio when automatic is off (default 16:9)
    bool world;                // World (default true)
    int fovMode;               // 0 Lock Horizontal, 1 Lock Vertical, 2 Fit,
                               // 3 Zoom, 4 Average (default 4)
    float fov;                 // FOV in degrees (default 78)
    float fovDelta;            // (fov - 78) / 180 * pi radians
    bool bonusGame;            // BonusGame (default true)
    bool hud;                  // HUD (default true)
    bool menus;                // Menus (default true)
    bool cursor;               // Cursor (default true)
    bool movies;               // Movies (default true)
    unsigned int movieLetterboxColour; // MovieLetterboxColour ARGB
};

struct LetterboxSettings
{
    LetterboxSettings();

    float aspectRatio; // AspectRatio (default 4:3)
    unsigned int colour; // Colour ARGB (default 0xFF000000)
};

class AspectRatioSupportHack
{
public:
    // True when AspectRatioSupport is enabled explicitly in ModLoader.ini or
    // requested/required by an enabled mod.
    static bool IsEnabled();
    static AspectRatioSupportSettings GetSettings();

    // Companion Letterbox hack. Requires AspectRatioSupport to be active.
    static bool IsLetterboxEnabled();
    static LetterboxSettings GetLetterboxSettings();

    // Runtime integration helpers. Both return their baseline input unchanged
    // while the hack is inactive, so engine call sites can query them
    // unconditionally and teardown is automatic when the hack is disabled.
    static float GetWorldAspect( float fallbackAspect, float automaticAspect );
    static float GetWorldFov( float baseFov, float aspect );

    // True when the hack controls FE layout for the requested group.
    // isHud selects the HUD switch; otherwise the Menus switch applies.
    static bool IsFeCategoryEnabled( bool isHud );

    // Computes the FE canvas fit factors (selector 0) from designAspect to
    // the active target aspect. Returns false and keeps 1:1 when the hack or
    // the requested HUD/Menus group is disabled.
    static bool GetFeScale( float designAspect, float automaticAspect,
                            bool isHud, float& scaleX, float& scaleY );

    // Render-scale correction for the 3D HUD coin, which is drawn outside
    // the Scrooby HUD layer with its own orthographic projection. Matches
    // the HUD canvas scale and compensates the orthographic camera aspect so
    // the coin keeps the 4:3 HUD size relative to the counter. Returns false
    // and keeps 1:1 when the hack or HUD group is disabled.
    static bool GetHudCoinScale( float cameraAspect, float automaticAspect,
                                 float& scaleX, float& scaleY );

    // Cursor option: FE icon scale factors (selector 0) computed from the
    // active layout aspect. Returns false and leaves 1:1 when disabled.
    static bool GetCursorScale( float automaticAspect,
                                float& scaleX, float& scaleY );

    // BonusGame option: applies world aspect/FOV adaptation to the bonus game
    // (Super Sprint) camera only when AspectRatioSupport, World and BonusGame
    // are all enabled, mirroring the launcher's nested hook install.
    static bool IsBonusGameEnabled();

    // Launcher FELayerRender name filter (Hud.pag/Menus, Foreground, Overlay,
    // GameSettings, ...). Page/element names are matched case-insensitively,
    // with or without the .pag suffix.
    static bool ShouldScaleFeElement( const char* pageName,
                                      const char* elementName );

    // Mirrors the launcher's ShouldAdjustFOV exclusion for special camera
    // shapes that must keep their authored FOV (iris/loading screen).
    static bool ShouldAdjustCameraFov( const char* cameraName );

    // Parses "16:9", "16/9", "4x3" or a plain positive ratio such as "1.5".
    static bool ParseAspectRatio( const std::string& text, float& aspect );

    // Resolves the aspect used by the hack: explicit AspectRatio when
    // AutomaticAspectRatio is off, otherwise the detected framebuffer aspect
    // (falling back to 4:3 when the detected value is invalid).
    static float ResolveTargetAspect( const AspectRatioSupportSettings& settings,
                                      float automaticAspect );
    static float ResolveLayoutAspect( const AspectRatioSupportSettings& settings,
                                      bool letterboxEnabled,
                                      const LetterboxSettings& letterbox,
                                      float automaticAspect );

    // F(x, b, c) = 2 * atan((c / b) * tan(x / 2)), angles in radians.
    static float ConvertFov( float fov, float fromAspect, float toAspect );

    // (FOV_degrees - 78) / 180 * pi.
    static float FovDelta( float fovDegrees );

    // Base FOV calculation hook (launcher 0x100460f0): adds delta and applies
    // the selected World/FOVMode conversion. FOVMode 0 keeps horizontal lock,
    // 1 converts to the display aspect, 2 Fit converts on screens at least
    // 4:3 wide, 3 Zoom converts on screens at most 4:3 wide and 4 Average
    // blends the two values. Mode 4 uses the average only with World on.
    static float AdjustBaseFov( float baseFov, float cameraAspect,
                                bool world, int fovMode, float fovDelta );

    // Camera GetFOV hook (launcher 0x10046260) for modes 0..3: converts from
    // the display aspect back to 4:3 where required and removes delta. Mode 4
    // is driven by the per-camera managed value in the engine hook; this
    // helper reports the mode-0 baseline (cameraFov - fovDelta) for it.
    static float AdjustCameraFov( float cameraFov, float cameraAspect,
                                  bool world, int fovMode, float fovDelta );

    // Front-end scale factors (launcher 0x10044840). Selector 1 returns
    // (aspect / cachedAspect, 1). Selector 2 and 0 return the reciprocal pair
    // depending on which side is wider, matching the launcher branches.
    static void ComputeFeScale( float aspect, float cachedAspect, int selector,
                                float& outX, float& outY );

    // Movie scale S (launcher 0x100465d0):
    // (viewportWidth / viewportHeight) / (movies ? cached : automatic).
    static float ComputeMovieScale( int viewportWidth, int viewportHeight,
                                    float cachedAspect, float automaticAspect,
                                    bool movies );

    // Result of the launcher's movie/letterbox rectangle update
    // (0x100466b0): centered position, original rect size and computed scale.
    struct LetterboxRect
    {
        LetterboxRect() : x( 0 ), y( 0 ), width( 0 ), height( 0 ),
                          scale( 0.0f ) {}

        int x;
        int y;
        int width;
        int height;
        float scale;
    };

    static LetterboxRect ComputeLetterboxRect( int viewportWidth,
                                                int viewportHeight,
                                                int rectWidth,
                                                int rectHeight,
                                                float movieScale,
                                                bool movies,
                                                bool updatePosition );

    // Centered rectangle with the requested aspect inside the viewport
    // (the visible area used by the Letterbox hack).
    static LetterboxRect ComputeAspectFitRect( int viewportWidth,
                                               int viewportHeight,
                                               float aspect );
};

#endif // MODHACKS_ASPECTRATIOSUPPORTHACK_H
