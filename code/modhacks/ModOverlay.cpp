#include <modhacks/ModOverlay.h>

#include <p3d/utility.hpp>
#include <pddi/pddi.hpp>
#include <pddi/base/romans.h>

#include <cmath>
#include <cstdlib>

ModScreenOverlay::ModScreenOverlay( int viewportWidth, int viewportHeight )
    : mWidth( viewportWidth ),
      mHeight( viewportHeight ),
      mNearZ( 0.0002f ),
      mValid( false ),
      mOldScissorLeft( 0 ),
      mOldScissorTop( 0 ),
      mOldScissorRight( 0 ),
      mOldScissorBottom( 0 ),
      mOldProjectionMode( 0 )
{
    if( p3d::pddi == NULL || p3d::device == NULL )
    {
        return;
    }
    if( mWidth <= 0 || mHeight <= 0 )
    {
        return;
    }

    p3d::pddi->PushState( static_cast< pddiStateMask >(
        PDDI_STATE_RENDER | PDDI_STATE_VIEW | PDDI_STATE_FOG |
        PDDI_STATE_STENCIL ) );

    pddiRect oldScissor;
    p3d::pddi->GetScissor( &oldScissor );
    mOldScissorLeft = oldScissor.left;
    mOldScissorTop = oldScissor.top;
    mOldScissorRight = oldScissor.right;
    mOldScissorBottom = oldScissor.bottom;
    mOldProjectionMode = static_cast< int >( p3d::pddi->GetProjectionMode() );

    pddiRect fullScissor( 0, 0, mWidth, mHeight );
    p3d::pddi->SetScissor( &fullScissor );
    p3d::pddi->SetProjectionMode( PDDI_PROJECTION_DEVICE );

    p3d::pddi->PushIdentityMatrix( PDDI_MATRIX_MODELVIEW );
    p3d::pddi->SetColourWrite( true, true, true, true );
    p3d::pddi->EnableZBuffer( false );
    p3d::pddi->SetZWrite( false );
    p3d::pddi->SetCullMode( PDDI_CULL_NONE );
    p3d::pddi->EnableFog( false );
    p3d::pddi->EnableStencilBuffer( false );

    float nearPlane = 1.0f;
    float farPlane = 1000.0f;
    float fov = 1.0f;
    float aspect = 1.0f;
    p3d::pddi->GetCamera( &nearPlane, &farPlane, &fov, &aspect );
    mNearZ = nearPlane + 0.0001f;
    mValid = true;
}

ModScreenOverlay::~ModScreenOverlay()
{
    if( !mValid )
    {
        return;
    }
    p3d::pddi->PopMatrix( PDDI_MATRIX_MODELVIEW );
    p3d::pddi->SetProjectionMode(
        static_cast< pddiProjectionMode >( mOldProjectionMode ) );
    pddiRect oldScissor( mOldScissorLeft, mOldScissorTop,
                         mOldScissorRight, mOldScissorBottom );
    p3d::pddi->SetScissor( &oldScissor );
    p3d::pddi->PopState( static_cast< pddiStateMask >(
        PDDI_STATE_RENDER | PDDI_STATE_VIEW | PDDI_STATE_FOG |
        PDDI_STATE_STENCIL ) );
}

bool ModScreenOverlay::IsValid() const
{
    return mValid;
}

void ModScreenOverlay::FillRect( int x, int y, int width, int height,
                                 unsigned int argb )
{
    if( !mValid || width <= 0 || height <= 0 || p3d::device == NULL )
    {
        return;
    }
    pddiShader* shader = p3d::device->NewShader( "simple" );
    if( shader == NULL )
    {
        return;
    }
    shader->SetInt( PDDI_SP_SHADEMODE, PDDI_SHADE_FLAT );
    shader->SetInt( PDDI_SP_BLENDMODE, PDDI_BLEND_ALPHA );

    pddiPrimStream* stream = p3d::pddi->BeginPrims(
        shader, PDDI_PRIM_TRIANGLES, PDDI_V_C, 6 );
    if( stream != NULL )
    {
        const pddiColour colour( argb );
        const float x0 = static_cast< float >( x );
        const float y0 = static_cast< float >( y );
        const float x1 = static_cast< float >( x + width );
        const float y1 = static_cast< float >( y + height );

        stream->Colour( colour ); stream->Coord( x0, y0, mNearZ );
        stream->Colour( colour ); stream->Coord( x1, y0, mNearZ );
        stream->Colour( colour ); stream->Coord( x1, y1, mNearZ );
        stream->Colour( colour ); stream->Coord( x0, y0, mNearZ );
        stream->Colour( colour ); stream->Coord( x1, y1, mNearZ );
        stream->Colour( colour ); stream->Coord( x0, y1, mNearZ );
        p3d::pddi->EndPrims( stream );
    }
    shader->Release();
}

int ModScreenOverlay::MeasureTextWidth( const char* text, float scale )
{
    if( text == NULL || scale <= 0.0f )
    {
        return 0;
    }
    const float xsize = 0.5f * scale;
    float basex = 0.0f;
    float maxWidth = 0.0f;
    for( const unsigned char* s =
             reinterpret_cast< const unsigned char* >( text );
         *s != 0; ++s )
    {
        if( *s == '\n' )
        {
            if( basex > maxWidth )
            {
                maxWidth = basex;
            }
            basex = 0.0f;
            continue;
        }
        if( *s == '\t' )
        {
            basex = std::floor( basex / 40.0f + 1.0f ) * 40.0f;
            continue;
        }
        if( *s < 32 || *s > 127 )
        {
            continue;
        }
        const int glyphIndex = static_cast< int >( *s ) - 32;
        const Glyph& glyph = GlyphTable[ glyphIndex ];
        const Stroke* stroke = &StrokeTable[ glyph.firstStroke ];
        const float maxX = 0.5f +
            static_cast< float >( std::abs( stroke[ 0 ].x ) ) * xsize;
        basex += maxX;
    }
    if( basex > maxWidth )
    {
        maxWidth = basex;
    }
    return static_cast< int >( std::ceil( maxWidth ) );
}

int ModScreenOverlay::MeasureTextHeight( float scale )
{
    if( scale <= 0.0f )
    {
        return 0;
    }
    return static_cast< int >( std::ceil( 15.0f * scale ) );
}

void ModScreenOverlay::DrawText( const char* text, int x, int y,
                                 unsigned int argb, float scale )
{
    if( !mValid || text == NULL || scale <= 0.0f )
    {
        return;
    }
    const float xsize = 0.5f * scale;
    const float ysize = 0.5f * scale;
    const float baseline = 10.0f * scale;
    const float descender = baseline + ( 5.0f * scale );
    const float PEN_UP = -50.0f;

    int vertexCount = 0;
    for( const unsigned char* s =
             reinterpret_cast< const unsigned char* >( text );
         *s != 0; ++s )
    {
        if( *s < 32 || *s > 127 )
        {
            continue;
        }
        vertexCount += GlyphTable[ *s - 32 ].nVerts;
    }
    if( vertexCount <= 0 )
    {
        return;
    }

    pddiPrimStream* stream = p3d::pddi->BeginPrims(
        NULL, PDDI_PRIM_LINES, PDDI_V_C, vertexCount );
    if( stream == NULL )
    {
        return;
    }

    const pddiColour colour( argb );
    float basex = static_cast< float >( x );
    float basey = static_cast< float >( y ) + baseline;

    for( const unsigned char* s =
             reinterpret_cast< const unsigned char* >( text );
         *s != 0; ++s )
    {
        if( *s == '\n' )
        {
            basex = static_cast< float >( x );
            basey += descender;
            continue;
        }
        if( *s == '\t' )
        {
            basex = std::floor( basex / 40.0f + 1.0f ) * 40.0f;
            continue;
        }
        if( *s < 32 || *s > 127 )
        {
            continue;
        }
        const int glyphIndex = static_cast< int >( *s ) - 32;
        const Glyph* glyph = &GlyphTable[ glyphIndex ];
        const Stroke* stroke = &StrokeTable[ glyph->firstStroke ];
        const float maxX = 0.5f +
            static_cast< float >( std::abs( stroke[ 0 ].x ) ) * xsize;
        basex += maxX;

        for( int i = 1; i < glyph->nStroke - 1; ++i )
        {
            if( stroke[ i + 1 ].x != static_cast< int >( PEN_UP ) )
            {
                rmt::Vector v;
                v.x = basex + xsize *
                    static_cast< float >( stroke[ i ].x );
                v.y = basey + ysize *
                    static_cast< float >( stroke[ i ].y );
                v.z = mNearZ;
                stream->Vertex( &v, colour );

                v.x = basex + xsize *
                    static_cast< float >( stroke[ i + 1 ].x );
                v.y = basey + ysize *
                    static_cast< float >( stroke[ i + 1 ].y );
                v.z = mNearZ;
                stream->Vertex( &v, colour );
            }
            else
            {
                ++i;
            }
        }
        basex += maxX;
    }
    p3d::pddi->EndPrims( stream );
}
