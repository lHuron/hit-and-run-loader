#ifndef MOCK_VIDEO_MODHACK_H
#define MOCK_VIDEO_MODHACK_H

#include <string>

namespace ModHack
{
    inline std::string ToLower( const std::string& text )
    {
        std::string lower;
        lower.reserve( text.size() );
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            const char c = text[ i ];
            lower += ( c >= 'A' && c <= 'Z' )
                ? static_cast< char >( c - 'A' + 'a' ) : c;
        }
        return lower;
    }
}

#endif
