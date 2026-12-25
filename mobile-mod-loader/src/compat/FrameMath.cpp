#include "FrameMath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace MobileModLoader
{
    namespace FrameMath
    {
        unsigned int TargetFrameMicros( int targetFrameRate )
        {
            if( targetFrameRate < 1 )
            {
                targetFrameRate = 1;
            }
            if( targetFrameRate > 1000 )
            {
                targetFrameRate = 1000;
            }
            return static_cast< unsigned int >(
                1000000ull / static_cast< unsigned long long >( targetFrameRate ) );
        }

        unsigned int SleepMicrosForWork( int targetFrameRate,
                                         unsigned int workMicros )
        {
            const unsigned int target = TargetFrameMicros( targetFrameRate );
            if( workMicros >= target )
            {
                return 0;
            }
            return target - workMicros;
        }

        bool ShouldLimitFrameRate( bool limitWhileLoading,
                                   bool limitWhileMenus,
                                   bool isLoading, bool isMenu )
        {
            if( isLoading && !limitWhileLoading )
            {
                return false;
            }
            if( isMenu && !limitWhileMenus )
            {
                return false;
            }
            return true;
        }

        double FpsFromTotal( unsigned int frames, double elapsedMs )
        {
            if( frames == 0 || elapsedMs <= 0.0 )
            {
                return 0.0;
            }
            return 1000.0 * static_cast< double >( frames ) / elapsedMs;
        }

        double FpsFromRmsFrameMs( double sumSquaredFrameMs,
                                  unsigned int frames )
        {
            if( frames == 0 || sumSquaredFrameMs <= 0.0 )
            {
                return 0.0;
            }
            const double mean = sumSquaredFrameMs /
                                static_cast< double >( frames );
            const double rms = std::sqrt( mean );
            if( rms <= 0.0 )
            {
                return 0.0;
            }
            return 1000.0 / rms;
        }

        std::string FormatFrameRate( double fps, int decimalPlaces )
        {
            if( decimalPlaces < 0 )
            {
                decimalPlaces = 0;
            }
            if( decimalPlaces > 2 )
            {
                decimalPlaces = 2;
            }
            if( !( fps >= 0.0 ) || fps > 99999.0 )
            {
                fps = 0.0;
            }
            char buffer[ 64 ];
            if( decimalPlaces == 0 )
            {
                std::snprintf( buffer, sizeof( buffer ), "%.0f FPS", fps );
            }
            else if( decimalPlaces == 1 )
            {
                std::snprintf( buffer, sizeof( buffer ), "%.1f FPS", fps );
            }
            else
            {
                std::snprintf( buffer, sizeof( buffer ), "%.2f FPS", fps );
            }
            return std::string( buffer );
        }

        unsigned int ParseColourArgb( const std::string& text,
                                      unsigned int fallback )
        {
            std::string trimmed;
            for( std::size_t i = 0; i < text.size(); ++i )
            {
                const char c = text[ i ];
                if( c != ' ' && c != '\t' && c != '\r' && c != '\n' )
                {
                    trimmed += c;
                }
            }
            if( trimmed.empty() )
            {
                return fallback;
            }
            if( trimmed.size() > 2 && trimmed[ 0 ] == '0' &&
                ( trimmed[ 1 ] == 'x' || trimmed[ 1 ] == 'X' ) )
            {
                trimmed = trimmed.substr( 2 );
            }
            else if( trimmed[ 0 ] == '#' )
            {
                trimmed = trimmed.substr( 1 );
            }
            if( trimmed.empty() || trimmed.size() > 8 )
            {
                return fallback;
            }
            char* end = NULL;
            const unsigned long value =
                std::strtoul( trimmed.c_str(), &end, 16 );
            if( end == trimmed.c_str() || *end != '\0' )
            {
                return fallback;
            }
            if( trimmed.size() <= 6 )
            {
                return 0xFF000000u | static_cast< unsigned int >( value );
            }
            if( trimmed.size() <= 8 )
            {
                return static_cast< unsigned int >( value );
            }
            return fallback;
        }

        unsigned int ScaleColourAlpha( unsigned int argb, double alpha )
        {
            if( alpha < 0.0 )
            {
                alpha = 0.0;
            }
            if( alpha > 1.0 )
            {
                alpha = 1.0;
            }
            const unsigned int a = ( argb >> 24 ) & 0xFFu;
            unsigned int scaled = static_cast< unsigned int >(
                static_cast< double >( a ) * alpha + 0.5 );
            if( scaled > 255u )
            {
                scaled = 255u;
            }
            return ( argb & 0x00FFFFFFu ) | ( scaled << 24 );
        }
    }
}
