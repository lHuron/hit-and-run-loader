#ifndef MODHACKS_HUDMAPPOSITIONHACK_H
#define MODHACKS_HUDMAPPOSITIONHACK_H

//=============================================================================
// HUDMapPosition support for AspectRatioSupport
//
// Positions the in-game radar (HudMap0) in one of the four visible viewport
// corners using the AspectRatioSupport option "HUDMapPosition". The position
// calculation uses the active AspectRatioSupport HUD scale so the radar stays
// at the corner of the visible area for 4:3, wide and Letterbox layouts.
//=============================================================================

class HUDMapPositionHack
{
public:
    enum eCorner
    {
        TOP_LEFT = 0,
        TOP_RIGHT = 1,
        BOTTOM_LEFT = 2,
        BOTTOM_RIGHT = 3,
        NUM_CORNERS
    };

    struct Settings
    {
        Settings() : enabled( false ), position( TOP_RIGHT ) {}

        bool enabled;
        int position;
    };

    static bool IsEnabled();
    static Settings GetSettings();
    static int GetPosition();

    // Returns the radar center in Scrooby design coordinates (640x480 for the
    // standard Hud page) so that its visual box sits in the requested corner
    // of the 4:3 HUD canvas with `margin` design units. `radarWidth/Height`
    // are the visual radar dimensions after the authored RADAR_SCALE. The
    // radar is placed in the same canvas space as every other HUD element,
    // so AspectRatioSupport/Letterbox scale it together with the rest of the
    // HUD instead of pinning it to the full viewport edge.
    static void ComputeCornerCenter( int position,
                                     float canvasWidth, float canvasHeight,
                                     float radarWidth, float radarHeight,
                                     float margin,
                                     float& centerX, float& centerY );

    // Translation to apply to the loaded HudMap0 children to reach the
    // requested corner while preserving authored position offsets baked into
    // the page (HUD Tweaks moves the radar chunks by HUDOffset). The reference
    // center is the unmodified Hud.pag radar center (530,100); with an
    // unmodified page this equals ComputeCornerCenter - loadedCenter, while
    // with HUD Tweaks the authored shift remains visible.
    static void ComputeCornerOffset( int position,
                                     float canvasWidth, float canvasHeight,
                                     float radarWidth, float radarHeight,
                                     float margin,
                                     float referenceCenterX,
                                     float referenceCenterY,
                                     float& offsetX, float& offsetY );

    static int ClampPosition( int position );
};

#endif // MODHACKS_HUDMAPPOSITIONHACK_H
