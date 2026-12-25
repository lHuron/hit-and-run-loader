#ifndef MOBILE_MOD_LOADER_UI_TYPES_H
#define MOBILE_MOD_LOADER_UI_TYPES_H

namespace MobileModLoader
{
    namespace Ui
    {
        // Inter is the official interface typeface. The four weights have
        // distinct roles:
        //   Regular  - descriptions, secondary information, general text
        //   Medium   - buttons, tabs and labels
        //   SemiBold - card titles, mod names and highlighted elements
        //   Bold     - main headings and important titles
        enum class FontWeight
        {
            Regular,
            Medium,
            SemiBold,
            Bold
        };

        struct Color
        {
            unsigned char r;
            unsigned char g;
            unsigned char b;
            unsigned char a;
        };

        struct Rect
        {
            float x;
            float y;
            float width;
            float height;

            bool Contains( float px, float py ) const
            {
                return px >= x && px < x + width && py >= y && py < y + height;
            }

            float Right() const { return x + width; }
            float Bottom() const { return y + height; }
        };
    }
}

#endif // MOBILE_MOD_LOADER_UI_TYPES_H
