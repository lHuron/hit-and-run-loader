#ifndef MOBILE_MOD_LOADER_UTIL_UTF8_H
#define MOBILE_MOD_LOADER_UTIL_UTF8_H

#include <cstddef>
#include <string>

namespace MobileModLoader
{
    namespace Ui
    {
        // Decodes one UTF-8 code point. Returns the next position; invalid
        // sequences yield U+FFFD and advance one byte.
        inline std::size_t DecodeUtf8( const std::string& text, std::size_t position,
                                       unsigned int& codepoint )
        {
            codepoint = 0xFFFD;
            if( position >= text.size() )
            {
                return position;
            }

            const unsigned char lead = static_cast< unsigned char >( text[ position ] );
            if( lead < 0x80 )
            {
                codepoint = lead;
                return position + 1;
            }

            int extra = 0;
            unsigned int value = 0;
            if( ( lead & 0xE0 ) == 0xC0 )
            {
                extra = 1;
                value = lead & 0x1Fu;
            }
            else if( ( lead & 0xF0 ) == 0xE0 )
            {
                extra = 2;
                value = lead & 0x0Fu;
            }
            else if( ( lead & 0xF8 ) == 0xF0 )
            {
                extra = 3;
                value = lead & 0x07u;
            }
            else
            {
                return position + 1;
            }

            if( position + static_cast< std::size_t >( extra ) >= text.size() )
            {
                return position + 1;
            }
            for( int i = 1; i <= extra; ++i )
            {
                const unsigned char continuation =
                    static_cast< unsigned char >( text[ position + static_cast< std::size_t >( i ) ] );
                if( ( continuation & 0xC0 ) != 0x80 )
                {
                    return position + 1;
                }
                value = ( value << 6 ) | ( continuation & 0x3Fu );
            }
            codepoint = value;
            return position + 1 + static_cast< std::size_t >( extra );
        }
    }
}

#endif // MOBILE_MOD_LOADER_UTIL_UTF8_H
