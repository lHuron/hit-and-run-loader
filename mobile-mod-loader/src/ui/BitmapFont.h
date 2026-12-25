#ifndef MOBILE_MOD_LOADER_BITMAP_FONT_H
#define MOBILE_MOD_LOADER_BITMAP_FONT_H

namespace MobileModLoader
{
    namespace Ui
    {
        // Embedded 5x7 uppercase bitmap font. Lowercase is folded to uppercase
        // and non-ASCII is rendered as '?'.
        const int kGlyphWidth = 5;
        const int kGlyphHeight = 7;
        const int kGlyphAdvance = 6;

        // Returns 7 rows; bit 4 is the leftmost pixel.
        const unsigned char* GetGlyph( char character );
    }
}

#endif // MOBILE_MOD_LOADER_BITMAP_FONT_H
