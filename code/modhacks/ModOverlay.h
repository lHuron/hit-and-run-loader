#ifndef MODHACKS_MODOVERLAY_H
#define MODHACKS_MODOVERLAY_H

//=============================================================================
// Release-safe 2D overlay drawing (filled rectangles + Roman stroke font).
//
// pddiBaseContext::DrawString compiles to a no-op under RAD_RELEASE, which is
// the Android release configuration. This helper renders primitives directly
// through PDDI so FrameRateCounter and the FreeCamera touch buttons work in
// release builds as well. Coordinates are screen pixels with the origin at
// the top-left corner. Colours are 0xAARRGGBB.
//=============================================================================

class ModScreenOverlay
{
public:
    ModScreenOverlay( int viewportWidth, int viewportHeight );
    ~ModScreenOverlay();

    bool IsValid() const;

    void FillRect( int x, int y, int width, int height, unsigned int argb );
    void DrawText( const char* text, int x, int y, unsigned int argb,
                   float scale = 1.0f );

    static int MeasureTextWidth( const char* text, float scale = 1.0f );
    static int MeasureTextHeight( float scale = 1.0f );

private:
    ModScreenOverlay( const ModScreenOverlay& );
    ModScreenOverlay& operator=( const ModScreenOverlay& );

    int mWidth;
    int mHeight;
    float mNearZ;
    bool mValid;
    int mOldScissorLeft;
    int mOldScissorTop;
    int mOldScissorRight;
    int mOldScissorBottom;
    int mOldProjectionMode;
};

#endif // MODHACKS_MODOVERLAY_H
