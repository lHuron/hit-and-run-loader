#ifndef MOBILE_MOD_LOADER_UI_RENDERER_H
#define MOBILE_MOD_LOADER_UI_RENDERER_H

#include "UiTypes.h"

#include <string>
#include <utility>
#include <vector>

struct SDL_Window;

namespace MobileModLoader
{
    namespace Ui
    {
        // Thin SDL2 drawing layer: rectangles, borders and bitmap text.
        // Only compiled for the Android (SDL2) UI target.
        class Renderer
        {
        public:
            Renderer();
            ~Renderer();

            bool Initialize( SDL_Window* window, std::string& error );
            void Shutdown();

            void BeginFrame();
            void EndFrame();
            void Clear( Color color );

            void FillRect( const Rect& rect, Color color );
            void DrawRect( const Rect& rect, Color color, float thickness );
            void FillCircle( float centerX, float centerY, float radius, Color color );
            // Filled rounded rectangle built from a central block and four
            // antialiased corner circles.
            void FillRoundedRect( const Rect& rect, float radius, Color color );
            // Scanline polygon fill (screen coordinates).
            void FillPolygon(
                const std::vector< std::pair< float, float > >& points,
                Color color );

            // Touch-sized hit area; the visual track is drawn centered.
            // `progress` (0..1) overrides the knob position for animation;
            // negative uses `on` directly.
            void DrawSwitch( const Rect& hitArea, bool on, bool enabled,
                             Color onColor, Color offColor, Color knobColor,
                             float progress = -1.0f );

            // Small cog icon centered in `area`. The center hole is punched
            // with `background` (the surface behind it).
            void DrawGear( const Rect& area, Color color, Color background );

            // Minimal vector icons drawn with primitives so no image
            // assets are needed.
            void DrawIconGrid( const Rect& area, Color color );
            void DrawIconBolt( const Rect& area, Color color );
            void DrawIconInfo( const Rect& area, Color color, Color background );
            void DrawPlayIcon( const Rect& area, Color color );
            void DrawChevron( const Rect& area, bool up, Color color );

            // Nested clipping (intersected with the current clip).
            void PushClip( const Rect& rect );
            void PopClip();

            void DrawText( const std::string& text, float x, float y, float pixelScale,
                           Color color, const Rect* clip,
                           FontWeight weight = FontWeight::Regular );
            float MeasureText( const std::string& text, float pixelScale,
                               FontWeight weight = FontWeight::Regular ) const;
            float TextHeight( float pixelScale ) const;

        private:
            Renderer( const Renderer& ) = delete;
            Renderer& operator=( const Renderer& ) = delete;

            class Impl;
            Impl* m_Impl;
        };
    }
}

#endif // MOBILE_MOD_LOADER_UI_RENDERER_H
