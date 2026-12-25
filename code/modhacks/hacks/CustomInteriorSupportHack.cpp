#include <modhacks/hacks/CustomInteriorSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::vector< CustomInteriorSupportHack::Interior > sInteriors;

    bool ParseFloat( const std::string& text, float minimum, float maximum,
                     float& out )
    {
        char* end = NULL;
        const double parsed = std::strtod( text.c_str(), &end );
        if( end == text.c_str() || *end != '\0' ||
            !std::isfinite( parsed ) || parsed < minimum ||
            parsed > maximum )
        {
            return false;
        }
        out = static_cast< float >( parsed );
        return true;
    }

    bool ParseLevel( const std::string& text, unsigned int& mask )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < 1 || parsed > 7 )
        {
            return false;
        }
        mask |= ( 1u << ( parsed - 1 ) );
        return true;
    }

    void CopyName( char* target, std::size_t targetSize,
                   const std::string& text )
    {
        const std::size_t length = text.size() < targetSize - 1
            ? text.size() : targetSize - 1;
        for( std::size_t i = 0; i < length; ++i )
        {
            target[ i ] = text[ i ];
        }
        target[ length ] = '\0';
    }

    // Mirror keys use the matrix cells XX..WW; the rows and columns are
    // ordered X, Y, Z, W (not alphabetical ASCII order, where W precedes X).
    int MatrixCellIndex( char row, char column )
    {
        int r = -1;
        int c = -1;
        switch( row )
        {
        case 'x': r = 0; break;
        case 'y': r = 1; break;
        case 'z': r = 2; break;
        case 'w': r = 3; break;
        default: return -1;
        }
        switch( column )
        {
        case 'x': c = 0; break;
        case 'y': c = 1; break;
        case 'z': c = 2; break;
        case 'w': c = 3; break;
        default: return -1;
        }
        return r * 4 + c;
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sInteriors.clear();

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomInteriorSupport.ini",
                                              entries ) )
        {
            return;
        }

        struct Building
        {
            CustomInteriorSupportHack::Interior interior;
            bool hasName;
            bool hasRadius;
            bool shapeOk;
            Building()
                : hasName( false ), hasRadius( false ), shapeOk( true )
            {
            }
        };
        std::map< unsigned int, Building > sections;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].section,
                                                 "Interior" ) )
            {
                continue;
            }
            Building& building = sections[ entries[ i ].sectionIndex ];
            const std::string key = ModHack::ToLower( entries[ i ].key );
            const std::string& value = entries[ i ].value;
            if( key == "name" )
            {
                if( !value.empty() && value.size() < 64 )
                {
                    CopyName( building.interior.name,
                              sizeof( building.interior.name ), value );
                    building.hasName = true;
                }
            }
            else if( key == "shapetype" )
            {
                building.shapeOk =
                    ModHack::EqualsCaseInsensitive( value, "Sphere" );
            }
            else if( key == "x" )
            {
                ParseFloat( value, -100000.0f, 100000.0f,
                            building.interior.x );
            }
            else if( key == "y" )
            {
                ParseFloat( value, -100000.0f, 100000.0f,
                            building.interior.y );
            }
            else if( key == "z" )
            {
                ParseFloat( value, -100000.0f, 100000.0f,
                            building.interior.z );
            }
            else if( key == "radius" )
            {
                if( ParseFloat( value, 1.0f, 500.0f,
                                building.interior.radius ) )
                {
                    building.hasRadius = true;
                }
            }
            else if( key == "level" )
            {
                ParseLevel( value, building.interior.levelMask );
            }
            else if( key == "resetambientcharacter" )
            {
                if( !value.empty() && value.size() < 64 )
                {
                    CopyName( building.interior.resetAmbientCharacter,
                              sizeof( building.interior.resetAmbientCharacter ),
                              value );
                }
            }
            else if( key.size() == 8 && key.compare( 0, 6, "mirror" ) == 0 )
            {
                const std::string cell = key.substr( 6, 2 );
                const int index = MatrixCellIndex( cell[ 0 ], cell[ 1 ] );
                if( index >= 0 )
                {
                    float parsed = 0.0f;
                    if( ParseFloat( value, -100000.0f, 100000.0f,
                                    parsed ) )
                    {
                        building.interior.mirror[ index ] = parsed;
                        building.interior.hasMirror = true;
                    }
                }
            }
        }

        for( std::map< unsigned int, Building >::iterator it =
                 sections.begin(); it != sections.end(); ++it )
        {
            Building& building = it->second;
            if( !building.hasName || !building.hasRadius ||
                !building.shapeOk || building.interior.levelMask == 0 )
            {
                continue;
            }
            if( building.interior.hasMirror )
            {
                bool allZero = true;
                for( int i = 0; i < 16; ++i )
                {
                    if( building.interior.mirror[ i ] != 0.0f )
                    {
                        allZero = false;
                        break;
                    }
                }
                // All-zero mirror entries are used by mods to disable a
                // default mirror; passing a singular matrix to the renderer
                // would corrupt the mirrored camera pass.
                if( allZero )
                {
                    building.interior.hasMirror = false;
                }
            }
            if( sInteriors.size() >= 32 )
            {
                break;
            }
            sInteriors.push_back( building.interior );
        }
    }
}

int CustomInteriorSupportHack::GetInteriors( Interior* out, int maxOut )
{
    if( out == NULL || maxOut <= 0 )
    {
        return 0;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    int count = 0;
    for( std::size_t i = 0;
         i < sInteriors.size() && count < maxOut; ++i )
    {
        out[ count++ ] = sInteriors[ i ];
    }
    return count;
}
