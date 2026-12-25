#include "HackSettings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace MobileModLoader
{
    namespace HackSettings
    {
        bool ParseFloat( const std::string& text, float minimum, float maximum,
                         float& value )
        {
            if( text.empty() )
            {
                return false;
            }
            const char* begin = text.c_str();
            char* end = NULL;
            const double parsed = std::strtod( begin, &end );
            if( end == begin || *end != '\0' || !std::isfinite( parsed ) )
            {
                return false;
            }
            float result = static_cast< float >( parsed );
            if( result < minimum )
            {
                result = minimum;
            }
            if( result > maximum )
            {
                result = maximum;
            }
            value = result;
            return true;
        }

        std::string FormatFloat( float value )
        {
            char buffer[ 32 ];
            std::snprintf( buffer, sizeof( buffer ), "%.6g",
                           static_cast< double >( value ) );
            return std::string( buffer );
        }

        std::string LevelKey( int levelIndex, int keyOffset )
        {
            char key[ 32 ];
            std::snprintf( key, sizeof( key ), "%d", levelIndex + keyOffset );
            return std::string( key );
        }
    }
}
