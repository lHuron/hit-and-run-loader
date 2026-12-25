#include "UiRenderer.h"

#include <SDL.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"

#include "util/Utf8.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            SDL_Rect ToSdlRect( const Rect& rect )
            {
                SDL_Rect out;
                out.x = static_cast< int >( rect.x + 0.5f );
                out.y = static_cast< int >( rect.y + 0.5f );
                out.w = static_cast< int >( rect.width + 0.5f );
                out.h = static_cast< int >( rect.height + 0.5f );
                return out;
            }

            // Requested em size for one unit of the UI's pixelScale. Chosen so
            // the cap height stays close to the previous 7px bitmap glyphs.
            const float kEmPerScale = 9.6f;

            const int kFirstCodepoint = 0x20;
            const int kBaseGlyphCount = 0x100 - kFirstCodepoint;
            const int kExtraCodepoints[] = {
                0x2013, // –
                0x2014, // —
                0x2018, // ‘
                0x2019, // ’
                0x201C, // “
                0x201D, // ”
                0x2026  // …
            };
            const int kExtraGlyphCount =
                static_cast< int >( sizeof( kExtraCodepoints ) / sizeof( kExtraCodepoints[ 0 ] ) );
            const int kGlyphCount = kBaseGlyphCount + kExtraGlyphCount;

            const char* const kFontFiles[ 4 ] = {
                "fonts/Inter-Regular.ttf",
                "fonts/Inter-Medium.ttf",
                "fonts/Inter-SemiBold.ttf",
                "fonts/Inter-Bold.ttf"
            };

            // Returns the index into Atlas::chars for a code point, or -1 when
            // the character is outside the packed ranges.
            int GlyphIndex( unsigned int codepoint )
            {
                if( codepoint >= static_cast< unsigned int >( kFirstCodepoint ) &&
                    codepoint < 0x100u )
                {
                    return static_cast< int >( codepoint ) - kFirstCodepoint;
                }
                for( int i = 0; i < kExtraGlyphCount; ++i )
                {
                    if( codepoint == static_cast< unsigned int >( kExtraCodepoints[ i ] ) )
                    {
                        return kBaseGlyphCount + i;
                    }
                }
                return -1;
            }

            struct Atlas
            {
                Atlas()
                    : texture( NULL ), width( 0 ), height( 0 ), ascent( 0.0f ),
                      descent( 0.0f ), lineHeight( 0.0f ), chars( kGlyphCount )
                {
                }

                SDL_Texture* texture;
                int width;
                int height;
                float ascent;
                float descent;
                float lineHeight;
                std::vector< stbtt_packedchar > chars;
            };
        }

        class Renderer::Impl
        {
        public:
            Impl()
                : renderer( NULL ), fontsLoaded( false )
            {
            }

            bool LoadFonts( std::string& error );
            Atlas* GetAtlas( FontWeight weight, float pixelScale );
            bool BuildAtlas( int weight, int pixelHeight, Atlas& atlas );
            void DestroyAtlases();

            SDL_Renderer* renderer;
            std::vector< unsigned char > fontData[ 4 ];
            stbtt_fontinfo fontInfos[ 4 ];
            bool fontsLoaded;
            std::map< std::pair< int, int >, Atlas > atlases; // [weight][pixel size]
            std::vector< SDL_Rect > clipStack;
        };

        bool Renderer::Impl::LoadFonts( std::string& error )
        {
            fontsLoaded = false;
            for( int i = 0; i < 4; ++i )
            {
                SDL_RWops* file = SDL_RWFromFile( kFontFiles[ i ], "rb" );
                if( file == NULL )
                {
                    error = std::string( "SDL_RWFromFile failed for " ) + kFontFiles[ i ] +
                            ": " + SDL_GetError();
                    return false;
                }

                const Sint64 size = SDL_RWseek( file, 0, RW_SEEK_END );
                if( size <= 0 || SDL_RWseek( file, 0, RW_SEEK_SET ) < 0 )
                {
                    SDL_RWclose( file );
                    error = std::string( "invalid font file: " ) + kFontFiles[ i ];
                    return false;
                }

                std::vector< unsigned char > data( static_cast< std::size_t >( size ) );
                const std::size_t read = SDL_RWread( file, &data[ 0 ], 1, data.size() );
                SDL_RWclose( file );
                if( read != data.size() )
                {
                    error = std::string( "short read for " ) + kFontFiles[ i ];
                    return false;
                }

                if( !stbtt_InitFont( &fontInfos[ i ], &data[ 0 ], 0 ) )
                {
                    error = std::string( "stbtt_InitFont failed for " ) + kFontFiles[ i ];
                    return false;
                }

                fontData[ i ].swap( data );
            }

            fontsLoaded = true;
            return true;
        }

        bool Renderer::Impl::BuildAtlas( int weight, int pixelHeight, Atlas& atlas )
        {
            std::vector< unsigned char > bitmap;
            std::vector< stbtt_packedchar > chars( kGlyphCount );
            std::vector< stbtt_pack_range > ranges;

            int width = 256;
            int height = 256;
            for( ;; )
            {
                bitmap.assign( static_cast< std::size_t >( width ) *
                                   static_cast< std::size_t >( height ),
                               0 );
                chars.assign( kGlyphCount, stbtt_packedchar() );
                ranges.clear();

                stbtt_pack_range base = {};
                base.font_size = -static_cast< float >( pixelHeight );
                base.first_unicode_codepoint_in_range = kFirstCodepoint;
                base.array_of_unicode_codepoints = NULL;
                base.num_chars = kBaseGlyphCount;
                base.chardata_for_range = &chars[ 0 ];
                ranges.push_back( base );

                for( int i = 0; i < kExtraGlyphCount; ++i )
                {
                    stbtt_pack_range extra = {};
                    extra.font_size = -static_cast< float >( pixelHeight );
                    extra.first_unicode_codepoint_in_range = kExtraCodepoints[ i ];
                    extra.array_of_unicode_codepoints = &kExtraCodepoints[ i ];
                    extra.num_chars = 1;
                    extra.chardata_for_range = &chars[ kBaseGlyphCount + i ];
                    ranges.push_back( extra );
                }

                stbtt_pack_context context;
                if( !stbtt_PackBegin( &context, &bitmap[ 0 ], width, height, 0, 1, NULL ) )
                {
                    return false;
                }
                const int packed = stbtt_PackFontRanges(
                    &context, &fontData[ weight ][ 0 ], 0, &ranges[ 0 ],
                    static_cast< int >( ranges.size() ) );
                stbtt_PackEnd( &context );

                if( packed )
                {
                    break;
                }
                if( width >= 2048 )
                {
                    return false;
                }
                width *= 2;
                height *= 2;
            }

            int usedHeight = 0;
            for( int i = 0; i < kGlyphCount; ++i )
            {
                if( chars[ i ].y1 > usedHeight )
                {
                    usedHeight = chars[ i ].y1;
                }
            }
            if( usedHeight <= 0 )
            {
                return false;
            }

            std::vector< unsigned int > pixels(
                static_cast< std::size_t >( width ) *
                static_cast< std::size_t >( usedHeight ) );
            for( int y = 0; y < usedHeight; ++y )
            {
                for( int x = 0; x < width; ++x )
                {
                    const std::size_t source =
                        static_cast< std::size_t >( y ) * static_cast< std::size_t >( width ) +
                        static_cast< std::size_t >( x );
                    // ARGB8888: white RGB with the glyph coverage as alpha.
                    pixels[ source ] =
                        ( static_cast< unsigned int >( bitmap[ source ] ) << 24 ) | 0x00FFFFFFu;
                }
            }

            SDL_Texture* texture = SDL_CreateTexture(
                renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
                width, usedHeight );
            if( texture == NULL )
            {
                return false;
            }
            if( SDL_UpdateTexture( texture, NULL, &pixels[ 0 ],
                                   width * static_cast< int >( sizeof( unsigned int ) ) ) != 0 )
            {
                SDL_DestroyTexture( texture );
                return false;
            }
            SDL_SetTextureScaleMode( texture, SDL_ScaleModeLinear );
            SDL_SetTextureBlendMode( texture, SDL_BLENDMODE_BLEND );

            const stbtt_fontinfo* info = &fontInfos[ weight ];
            const float scale =
                stbtt_ScaleForMappingEmToPixels( info, static_cast< float >( pixelHeight ) );
            int ascent = 0;
            int descent = 0;
            int lineGap = 0;
            stbtt_GetFontVMetrics( info, &ascent, &descent, &lineGap );

            atlas.texture = texture;
            atlas.width = width;
            atlas.height = usedHeight;
            atlas.ascent = static_cast< float >( ascent ) * scale;
            atlas.descent = static_cast< float >( descent ) * scale;
            atlas.lineHeight = static_cast< float >( ascent - descent ) * scale;
            atlas.chars.swap( chars );
            return true;
        }

        Atlas* Renderer::Impl::GetAtlas( FontWeight weight, float pixelScale )
        {
            if( !fontsLoaded )
            {
                return NULL;
            }

            const int weightIndex = static_cast< int >( weight );
            if( weightIndex < 0 || weightIndex >= 4 )
            {
                return NULL;
            }

            int pixelHeight = static_cast< int >( std::lround( kEmPerScale * pixelScale ) );
            if( pixelHeight < 1 )
            {
                pixelHeight = 1;
            }

            const std::pair< int, int > key( weightIndex, pixelHeight );
            std::map< std::pair< int, int >, Atlas >::iterator found = atlases.find( key );
            if( found != atlases.end() )
            {
                return &found->second;
            }

            Atlas atlas;
            if( !BuildAtlas( weightIndex, pixelHeight, atlas ) )
            {
                return NULL;
            }

            std::pair< std::map< std::pair< int, int >, Atlas >::iterator, bool > inserted =
                atlases.insert( std::make_pair( key, std::move( atlas ) ) );
            return &inserted.first->second;
        }

        void Renderer::Impl::DestroyAtlases()
        {
            for( std::map< std::pair< int, int >, Atlas >::iterator it = atlases.begin();
                 it != atlases.end(); ++it )
            {
                if( it->second.texture != NULL )
                {
                    SDL_DestroyTexture( it->second.texture );
                    it->second.texture = NULL;
                }
            }
            atlases.clear();
        }

        Renderer::Renderer()
            : m_Impl( new Impl() )
        {
        }

        Renderer::~Renderer()
        {
            Shutdown();
            delete m_Impl;
        }

        bool Renderer::Initialize( SDL_Window* window, std::string& error )
        {
            error.clear();
            Shutdown();

            m_Impl->renderer = SDL_CreateRenderer(
                window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC );
            if( m_Impl->renderer == NULL )
            {
                m_Impl->renderer = SDL_CreateRenderer(
                    window, -1, SDL_RENDERER_SOFTWARE );
            }
            if( m_Impl->renderer == NULL )
            {
                error = std::string( "SDL_CreateRenderer failed: " ) + SDL_GetError();
                return false;
            }

            SDL_SetRenderDrawBlendMode( m_Impl->renderer, SDL_BLENDMODE_BLEND );

            if( !m_Impl->LoadFonts( error ) )
            {
                Shutdown();
                return false;
            }

            return true;
        }

        void Renderer::Shutdown()
        {
            if( m_Impl == NULL )
            {
                return;
            }
            m_Impl->DestroyAtlases();
            for( int i = 0; i < 4; ++i )
            {
                m_Impl->fontData[ i ].clear();
            }
            m_Impl->fontsLoaded = false;
            if( m_Impl->renderer != NULL )
            {
                SDL_DestroyRenderer( m_Impl->renderer );
                m_Impl->renderer = NULL;
            }
        }

        void Renderer::BeginFrame()
        {
        }

        void Renderer::EndFrame()
        {
            SDL_RenderPresent( m_Impl->renderer );
        }

        void Renderer::Clear( Color color )
        {
            SDL_SetRenderDrawColor( m_Impl->renderer, color.r, color.g, color.b, color.a );
            SDL_RenderClear( m_Impl->renderer );
        }

        void Renderer::FillRect( const Rect& rect, Color color )
        {
            SDL_SetRenderDrawColor( m_Impl->renderer, color.r, color.g, color.b, color.a );
            const SDL_Rect sdl = ToSdlRect( rect );
            SDL_RenderFillRect( m_Impl->renderer, &sdl );
        }

        void Renderer::DrawRect( const Rect& rect, Color color, float thickness )
        {
            const float t = thickness > 0.0f ? thickness : 1.0f;
            FillRect( Rect{ rect.x, rect.y, rect.width, t }, color );
            FillRect( Rect{ rect.x, rect.Bottom() - t, rect.width, t }, color );
            FillRect( Rect{ rect.x, rect.y, t, rect.height }, color );
            FillRect( Rect{ rect.Right() - t, rect.y, t, rect.height }, color );
        }

        void Renderer::FillCircle( float centerX, float centerY, float radius, Color color )
        {
            if( m_Impl->renderer == NULL || radius <= 0.0f )
            {
                return;
            }
            // One horizontal span per pixel row, with the two end pixels at
            // fractional alpha. Cheap antialiasing: the switch knob and the
            // cog no longer look jagged.
            const int top = static_cast< int >( std::floor( centerY - radius ) );
            const int bottom = static_cast< int >( std::ceil( centerY + radius ) );
            for( int y = top; y <= bottom; ++y )
            {
                const float dy = ( static_cast< float >( y ) + 0.5f ) - centerY;
                const float span = radius * radius - dy * dy;
                if( span <= 0.0f )
                {
                    continue;
                }
                const float half = std::sqrt( span );
                const float left = centerX - half;
                const float right = centerX + half;
                const int firstFull = static_cast< int >( std::ceil( left ) );
                const int lastFull = static_cast< int >( std::floor( right ) ) - 1;

                SDL_SetRenderDrawColor( m_Impl->renderer, color.r, color.g, color.b, color.a );
                if( firstFull <= lastFull )
                {
                    SDL_RenderDrawLine( m_Impl->renderer, firstFull, y, lastFull, y );
                }

                const auto edge = [ & ]( int x, float coverage ) {
                    if( coverage <= 0.02f )
                    {
                        return;
                    }
                    if( coverage > 1.0f )
                    {
                        coverage = 1.0f;
                    }
                    SDL_SetRenderDrawColor(
                        m_Impl->renderer, color.r, color.g, color.b,
                        static_cast< Uint8 >( static_cast< float >( color.a ) * coverage ) );
                    SDL_RenderDrawPoint( m_Impl->renderer, x, y );
                };
                edge( firstFull - 1, static_cast< float >( firstFull ) - left );
                edge( lastFull + 1, right - static_cast< float >( lastFull + 1 ) );
            }
        }

        void Renderer::FillRoundedRect( const Rect& rect, float radius, Color color )
        {
            if( m_Impl->renderer == NULL || rect.width <= 0.0f ||
                rect.height <= 0.0f )
            {
                return;
            }
            const float maxRadius =
                std::min( rect.width, rect.height ) * 0.5f;
            const float r = std::max( 0.0f, std::min( radius, maxRadius ) );
            if( r < 0.5f )
            {
                FillRect( rect, color );
                return;
            }

            // Draw one horizontal span per pixel row. The old implementation
            // composed the shape from two FillRects and four FillCircles; with
            // fractional scroll offsets (touch drag) each piece rounded its
            // own coordinates independently, so the bottom edge and corners
            // could shift by one pixel and translucent tracks were drawn
            // twice where pieces overlapped. A single scanline pass keeps the
            // shape coherent at every scroll position and avoids overdraw.
            const float left = rect.x;
            const float right = rect.x + rect.width;
            const float top = rect.y;
            const float bottom = rect.y + rect.height;

            const int firstRow = static_cast< int >( std::floor( top ) );
            const int lastRow = static_cast< int >( std::ceil( bottom ) ) - 1;

            for( int row = firstRow; row <= lastRow; ++row )
            {
                const float py = static_cast< float >( row ) + 0.5f;
                float rowLeft = left;
                float rowRight = right;

                if( py < top + r )
                {
                    const float centerY = top + r;
                    const float dy = py - centerY;
                    const float span = r * r - dy * dy;
                    if( span <= 0.0f )
                    {
                        continue;
                    }
                    const float half = std::sqrt( span );
                    rowLeft = left + r - half;
                    rowRight = right - r + half;
                }
                else if( py > bottom - r )
                {
                    const float centerY = bottom - r;
                    const float dy = py - centerY;
                    const float span = r * r - dy * dy;
                    if( span <= 0.0f )
                    {
                        continue;
                    }
                    const float half = std::sqrt( span );
                    rowLeft = left + r - half;
                    rowRight = right - r + half;
                }
                else if( py < top || py > bottom )
                {
                    continue;
                }

                if( rowRight <= rowLeft )
                {
                    continue;
                }
                const int firstFull =
                    static_cast< int >( std::ceil( rowLeft ) );
                const int lastFull =
                    static_cast< int >( std::floor( rowRight ) ) - 1;

                SDL_SetRenderDrawColor( m_Impl->renderer, color.r, color.g,
                                        color.b, color.a );
                if( firstFull <= lastFull )
                {
                    SDL_RenderDrawLine( m_Impl->renderer, firstFull, row,
                                        lastFull, row );
                }

                const auto edge = [ & ]( int x, float coverage ) {
                    if( coverage <= 0.02f )
                    {
                        return;
                    }
                    if( coverage > 1.0f )
                    {
                        coverage = 1.0f;
                    }
                    SDL_SetRenderDrawColor(
                        m_Impl->renderer, color.r, color.g, color.b,
                        static_cast< Uint8 >( static_cast< float >( color.a ) *
                                              coverage ) );
                    SDL_RenderDrawPoint( m_Impl->renderer, x, row );
                };
                edge( firstFull - 1,
                      static_cast< float >( firstFull ) - rowLeft );
                edge( lastFull + 1,
                      rowRight - static_cast< float >( lastFull + 1 ) );
            }
        }

        void Renderer::FillPolygon(
            const std::vector< std::pair< float, float > >& points,
            Color color )
        {
            if( m_Impl->renderer == NULL || points.size() < 3 )
            {
                return;
            }
            float minY = points[ 0 ].second;
            float maxY = points[ 0 ].second;
            float minX = points[ 0 ].first;
            float maxX = points[ 0 ].first;
            for( std::size_t i = 1; i < points.size(); ++i )
            {
                minY = std::min( minY, points[ i ].second );
                maxY = std::max( maxY, points[ i ].second );
                minX = std::min( minX, points[ i ].first );
                maxX = std::max( maxX, points[ i ].first );
            }
            (void)minX;
            (void)maxX;
            SDL_SetRenderDrawColor( m_Impl->renderer, color.r, color.g, color.b, color.a );
            const int firstRow = static_cast< int >( std::floor( minY ) );
            const int lastRow = static_cast< int >( std::ceil( maxY ) );
            std::vector< float > crossings;
            for( int row = firstRow; row <= lastRow; ++row )
            {
                const float y = static_cast< float >( row ) + 0.5f;
                crossings.clear();
                for( std::size_t i = 0; i < points.size(); ++i )
                {
                    const std::pair< float, float >& a = points[ i ];
                    const std::pair< float, float >& b =
                        points[ ( i + 1 ) % points.size() ];
                    if( ( a.second <= y && b.second > y ) ||
                        ( b.second <= y && a.second > y ) )
                    {
                        const float t =
                            ( y - a.second ) / ( b.second - a.second );
                        crossings.push_back( a.first + ( b.first - a.first ) * t );
                    }
                }
                std::sort( crossings.begin(), crossings.end() );
                for( std::size_t i = 0; i + 1 < crossings.size(); i += 2 )
                {
                    const int left = static_cast< int >( std::ceil( crossings[ i ] ) );
                    const int right = static_cast< int >( std::floor( crossings[ i + 1 ] ) );
                    if( right >= left )
                    {
                        SDL_RenderDrawLine( m_Impl->renderer, left, row, right, row );
                    }
                }
            }
        }

        void Renderer::DrawSwitch( const Rect& hitArea, bool on, bool enabled,
                                   Color onColor, Color offColor, Color knobColor,
                                   float progress )
        {
            const float t = progress < 0.0f ? ( on ? 1.0f : 0.0f )
                                            : std::max( 0.0f, std::min( 1.0f, progress ) );
            // Bigger than before: the track fills most of the touch area so
            // it is easy to see and tap.
            const float trackHeight = hitArea.height * 0.60f;
            const float trackWidth = trackHeight * 2.0f;
            const float trackX = hitArea.x + ( hitArea.width - trackWidth ) * 0.5f;
            const float trackY = hitArea.y + ( hitArea.height - trackHeight ) * 0.5f;
            const float radius = trackHeight * 0.5f;

            Color track;
            track.r = static_cast< unsigned char >(
                offColor.r + ( onColor.r - offColor.r ) * t );
            track.g = static_cast< unsigned char >(
                offColor.g + ( onColor.g - offColor.g ) * t );
            track.b = static_cast< unsigned char >(
                offColor.b + ( onColor.b - offColor.b ) * t );
            track.a = 255;
            if( !enabled )
            {
                track.r = static_cast< unsigned char >( track.r / 2 );
                track.g = static_cast< unsigned char >( track.g / 2 );
                track.b = static_cast< unsigned char >( track.b / 2 );
                track.a = 180;
            }

            FillRoundedRect( Rect{ trackX, trackY, trackWidth, trackHeight },
                             radius, track );

            const float knobRadius = radius - 2.5f;
            const float knobX = trackX + radius + ( trackWidth - 2.0f * radius ) * t;
            Color knob = knobColor;
            if( !enabled )
            {
                knob.a = 140;
            }
            FillCircle( knobX, trackY + radius, knobRadius, knob );
        }

        void Renderer::DrawGear( const Rect& area, Color color, Color background )
        {
            const float centerX = area.x + area.width * 0.5f;
            const float centerY = area.y + area.height * 0.5f;
            const float radius = std::min( area.width, area.height ) * 0.30f;
            const float pi = 3.14159265f;

            // Eight rounded teeth around the rim, then the body and the hole.
            for( int i = 0; i < 8; ++i )
            {
                const float angle = static_cast< float >( i ) * ( pi / 4.0f );
                FillCircle( centerX + std::cos( angle ) * radius * 0.92f,
                            centerY + std::sin( angle ) * radius * 0.92f,
                            radius * 0.32f, color );
            }
            FillCircle( centerX, centerY, radius, color );
            FillCircle( centerX, centerY, radius * 0.44f, background );
        }

        void Renderer::DrawIconGrid( const Rect& area, Color color )
        {
            const float size = std::min( area.width, area.height );
            const float cell = size * 0.36f;
            const float gap = size * 0.12f;
            const float total = cell * 2.0f + gap;
            const float x = area.x + ( area.width - total ) * 0.5f;
            const float y = area.y + ( area.height - total ) * 0.5f;
            for( int row = 0; row < 2; ++row )
            {
                for( int column = 0; column < 2; ++column )
                {
                    Rect cellRect;
                    cellRect.x = x + static_cast< float >( column ) * ( cell + gap );
                    cellRect.y = y + static_cast< float >( row ) * ( cell + gap );
                    cellRect.width = cell;
                    cellRect.height = cell;
                    FillRoundedRect( cellRect, cell * 0.25f, color );
                }
            }
        }

        void Renderer::DrawIconBolt( const Rect& area, Color color )
        {
            static const float kPoints[ 6 ][ 2 ] =
            {
                { 0.58f, 0.04f }, { 0.20f, 0.56f }, { 0.46f, 0.56f },
                { 0.38f, 0.96f }, { 0.82f, 0.40f }, { 0.55f, 0.40f }
            };
            std::vector< std::pair< float, float > > points;
            points.reserve( 6 );
            for( int i = 0; i < 6; ++i )
            {
                points.push_back( std::make_pair(
                    area.x + area.width * kPoints[ i ][ 0 ],
                    area.y + area.height * kPoints[ i ][ 1 ] ) );
            }
            FillPolygon( points, color );
        }

        void Renderer::DrawIconInfo( const Rect& area, Color color, Color background )
        {
            const float centerX = area.x + area.width * 0.5f;
            const float centerY = area.y + area.height * 0.5f;
            const float radius = std::min( area.width, area.height ) * 0.32f;
            FillCircle( centerX, centerY, radius, color );
            FillCircle( centerX, centerY, radius * 0.74f, background );
            FillCircle( centerX, centerY - radius * 0.36f, radius * 0.11f, color );
            FillRect( Rect{ centerX - radius * 0.11f,
                            centerY - radius * 0.08f,
                            radius * 0.22f, radius * 0.44f }, color );
        }

        void Renderer::DrawPlayIcon( const Rect& area, Color color )
        {
            std::vector< std::pair< float, float > > points;
            points.push_back( std::make_pair( area.x + area.width * 0.28f,
                                              area.y + area.height * 0.16f ) );
            points.push_back( std::make_pair( area.x + area.width * 0.80f,
                                              area.y + area.height * 0.50f ) );
            points.push_back( std::make_pair( area.x + area.width * 0.28f,
                                              area.y + area.height * 0.84f ) );
            FillPolygon( points, color );
        }

        void Renderer::DrawChevron( const Rect& area, bool up, Color color )
        {
            std::vector< std::pair< float, float > > points;
            if( up )
            {
                points.push_back( std::make_pair( area.x + area.width * 0.50f,
                                                  area.y + area.height * 0.30f ) );
                points.push_back( std::make_pair( area.x + area.width * 0.80f,
                                                  area.y + area.height * 0.68f ) );
                points.push_back( std::make_pair( area.x + area.width * 0.20f,
                                                  area.y + area.height * 0.68f ) );
            }
            else
            {
                points.push_back( std::make_pair( area.x + area.width * 0.50f,
                                                  area.y + area.height * 0.70f ) );
                points.push_back( std::make_pair( area.x + area.width * 0.80f,
                                                  area.y + area.height * 0.32f ) );
                points.push_back( std::make_pair( area.x + area.width * 0.20f,
                                                  area.y + area.height * 0.32f ) );
            }
            FillPolygon( points, color );
        }

        void Renderer::PushClip( const Rect& rect )
        {
            SDL_Rect clip = ToSdlRect( rect );
            if( !m_Impl->clipStack.empty() )
            {
                const SDL_Rect& parent = m_Impl->clipStack.back();
                const int left = std::max( parent.x, clip.x );
                const int top = std::max( parent.y, clip.y );
                const int right = std::min( parent.x + parent.w, clip.x + clip.w );
                const int bottom = std::min( parent.y + parent.h, clip.y + clip.h );
                clip.x = left;
                clip.y = top;
                clip.w = std::max( 0, right - left );
                clip.h = std::max( 0, bottom - top );
            }
            m_Impl->clipStack.push_back( clip );
            SDL_RenderSetClipRect( m_Impl->renderer, &clip );
        }

        void Renderer::PopClip()
        {
            if( m_Impl->clipStack.empty() )
            {
                return;
            }
            m_Impl->clipStack.pop_back();
            if( m_Impl->clipStack.empty() )
            {
                SDL_RenderSetClipRect( m_Impl->renderer, NULL );
            }
            else
            {
                SDL_RenderSetClipRect( m_Impl->renderer, &m_Impl->clipStack.back() );
            }
        }

        void Renderer::DrawText( const std::string& text, float x, float y,
                                 float pixelScale, Color color, const Rect* clip,
                                 FontWeight weight )
        {
            Atlas* atlas = m_Impl->GetAtlas( weight, pixelScale );
            if( atlas == NULL || atlas->texture == NULL )
            {
                return;
            }

            if( clip != NULL )
            {
                PushClip( *clip );
            }

            SDL_SetTextureColorMod( atlas->texture, color.r, color.g, color.b );
            SDL_SetTextureAlphaMod( atlas->texture, color.a );

            float penX = x;
            std::size_t position = 0;
            while( position < text.size() )
            {
                unsigned int codepoint = 0;
                position = DecodeUtf8( text, position, codepoint );
                int glyph = GlyphIndex( codepoint );
                if( glyph < 0 )
                {
                    glyph = GlyphIndex( '?' );
                }
                if( glyph < 0 )
                {
                    continue;
                }

                const stbtt_packedchar& packed = atlas->chars[ glyph ];
                if( packed.x1 > packed.x0 && packed.y1 > packed.y0 )
                {
                    SDL_Rect source;
                    source.x = packed.x0;
                    source.y = packed.y0;
                    source.w = packed.x1 - packed.x0;
                    source.h = packed.y1 - packed.y0;

                    float quadX = penX;
                    float quadY = y + atlas->ascent;
                    stbtt_aligned_quad quad;
                    stbtt_GetPackedQuad( &atlas->chars[ 0 ], atlas->width, atlas->height,
                                         glyph, &quadX, &quadY, &quad, 0 );

                    SDL_FRect dest;
                    dest.x = quad.x0;
                    dest.y = quad.y0;
                    dest.w = quad.x1 - quad.x0;
                    dest.h = quad.y1 - quad.y0;
                    SDL_RenderCopyF( m_Impl->renderer, atlas->texture, &source, &dest );
                }
                penX += packed.xadvance;
            }

            if( clip != NULL )
            {
                PopClip();
            }
        }

        float Renderer::MeasureText( const std::string& text, float pixelScale,
                                     FontWeight weight ) const
        {
            Atlas* atlas = m_Impl->GetAtlas( weight, pixelScale );
            if( atlas == NULL )
            {
                return 0.0f;
            }

            float width = 0.0f;
            std::size_t position = 0;
            while( position < text.size() )
            {
                unsigned int codepoint = 0;
                position = DecodeUtf8( text, position, codepoint );
                int glyph = GlyphIndex( codepoint );
                if( glyph < 0 )
                {
                    glyph = GlyphIndex( '?' );
                }
                if( glyph >= 0 )
                {
                    width += atlas->chars[ glyph ].xadvance;
                }
            }
            return width;
        }

        float Renderer::TextHeight( float pixelScale ) const
        {
            Atlas* atlas = m_Impl->GetAtlas( FontWeight::Regular, pixelScale );
            return atlas != NULL ? atlas->lineHeight : 0.0f;
        }
    }
}
