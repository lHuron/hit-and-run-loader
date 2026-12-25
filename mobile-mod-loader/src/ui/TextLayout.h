#ifndef MOBILE_MOD_LOADER_TEXT_LAYOUT_H
#define MOBILE_MOD_LOADER_TEXT_LAYOUT_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        // Maximum number of characters shown for card descriptions and author
        // names. The ellipsis counts towards the limit.
        const std::size_t kMaxCardTextCharacters = 70;

        // Word-wraps `text` to `maxWidth`, limiting the result to `maxLines`.
        // When the text does not fit, the last line ends with "...".
        // `measure` returns the width of a candidate string; it is provided by
        // the renderer (bitmap today, TrueType later).
        std::vector< std::string > WrapText(
            const std::string& text,
            float maxWidth,
            std::size_t maxLines,
            const std::function< float( const std::string& ) >& measure );

        // Limits `text` to `maxCharacters` Unicode code points (letters,
        // digits, spaces, punctuation and symbols all count). When it is
        // longer, the result ends with "..." and the ellipsis is included in
        // the limit. The input string is never modified.
        std::string TruncateByCharacters( const std::string& text,
                                          std::size_t maxCharacters );
    }
}

#endif // MOBILE_MOD_LOADER_TEXT_LAYOUT_H
