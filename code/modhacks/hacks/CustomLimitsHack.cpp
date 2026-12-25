#include <modhacks/hacks/CustomLimitsHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cmath>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    struct IntegerLimit
    {
        IntegerLimit()
            : hasValue( false ), minimum( 0 ), maximum( 0 ), hasBlank( false )
        {
        }

        bool hasValue;
        int minimum;
        int maximum;
        bool hasBlank;
    };

    struct FloatLimit
    {
        FloatLimit() : hasValue( false ), maximum( 0.0f ) {}

        bool hasValue;
        float maximum;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< std::string, IntegerLimit > sIntegerValues;
    std::map< std::string, FloatLimit > sFloatValues;

    void Trim( std::string& text )
    {
        std::size_t begin = 0;
        while( begin < text.size() &&
               ( text[ begin ] == ' ' || text[ begin ] == '\t' ||
                 text[ begin ] == '\r' || text[ begin ] == '\n' ) )
        {
            ++begin;
        }
        std::size_t end = text.size();
        while( end > begin &&
               ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                 text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
        {
            --end;
        }
        text = text.substr( begin, end - begin );
    }

    void ParseEntries( const std::string& sourceText )
    {
        std::string text = sourceText;
        if( text.size() >= 3 &&
            static_cast< unsigned char >( text[ 0 ] ) == 0xEF &&
            static_cast< unsigned char >( text[ 1 ] ) == 0xBB &&
            static_cast< unsigned char >( text[ 2 ] ) == 0xBF )
        {
            text.erase( 0, 3 );
        }

        std::string section;
        std::size_t lineStart = 0;
        while( lineStart <= text.size() )
        {
            std::size_t lineEnd = text.find( '\n', lineStart );
            if( lineEnd == std::string::npos )
            {
                lineEnd = text.size();
            }
            std::string line = text.substr( lineStart,
                                            lineEnd - lineStart );
            lineStart = lineEnd + 1;
            Trim( line );
            if( line.empty() || line[ 0 ] == ';' || line[ 0 ] == '#' )
            {
                continue;
            }
            if( line[ 0 ] == '[' )
            {
                const std::size_t close = line.find( ']' );
                if( close != std::string::npos )
                {
                    section = line.substr( 1, close - 1 );
                    Trim( section );
                    section = ModHack::ToLower( section );
                }
                continue;
            }
            const std::size_t equals = line.find( '=' );
            if( equals == std::string::npos )
            {
                continue;
            }

            std::string key = line.substr( 0, equals );
            std::string value = line.substr( equals + 1 );
            Trim( key );
            Trim( value );
            key = ModHack::ToLower( key );
            if( section.empty() || key.empty() )
            {
                continue;
            }
            const std::string mapKey = section + '\x1f' + key;
            if( value.empty() )
            {
                IntegerLimit& limit = sIntegerValues[ mapKey ];
                limit.hasBlank = true;
                continue;
            }

            char* end = NULL;
            const long parsedInteger = std::strtol( value.c_str(), &end, 10 );
            if( end != value.c_str() && *end == '\0' &&
                parsedInteger >= -1000000 && parsedInteger <= 1000000 )
            {
                IntegerLimit& limit = sIntegerValues[ mapKey ];
                const int parsed = static_cast< int >( parsedInteger );
                if( !limit.hasValue )
                {
                    limit.minimum = parsed;
                    limit.maximum = parsed;
                    limit.hasValue = true;
                }
                else
                {
                    if( parsed < limit.minimum )
                    {
                        limit.minimum = parsed;
                    }
                    if( parsed > limit.maximum )
                    {
                        limit.maximum = parsed;
                    }
                }
            }

            end = NULL;
            const float parsedFloat = std::strtof( value.c_str(), &end );
            if( end != value.c_str() && *end == '\0' &&
                std::isfinite( parsedFloat ) &&
                parsedFloat >= -1000000.0f && parsedFloat <= 1000000.0f )
            {
                FloatLimit& limit = sFloatValues[ mapKey ];
                if( !limit.hasValue || parsedFloat > limit.maximum )
                {
                    limit.maximum = parsedFloat;
                    limit.hasValue = true;
                }
            }
        }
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
        sIntegerValues.clear();
        sFloatValues.clear();

        std::vector< MobileModLoader::ModHackFileSource > sources;
        if( !MobileModLoader::GetHackFileSources( "CustomLimits.ini", sources ) )
        {
            return;
        }
        for( std::size_t i = 0; i < sources.size(); ++i )
        {
            ParseEntries( sources[ i ].text );
        }
    }

    int ClampInt( int value, int minimum, int maximum )
    {
        if( value < minimum )
        {
            value = minimum;
        }
        if( value > maximum )
        {
            value = maximum;
        }
        return value;
    }

    float ClampFloat( float value, float minimum, float maximum )
    {
        if( value < minimum )
        {
            value = minimum;
        }
        if( value > maximum )
        {
            value = maximum;
        }
        return value;
    }
}

int CustomLimitsHack::GetLimit( const char* section, const char* key,
                                int defaultValue, int minimum, int maximum )
{
    if( minimum > maximum )
    {
        const int swap = minimum;
        minimum = maximum;
        maximum = swap;
    }
    defaultValue = ClampInt( defaultValue, minimum, maximum );
    if( section == NULL || key == NULL )
    {
        return defaultValue;
    }

    const std::string lookup =
        ModHack::ToLower( std::string( section ) ) + '\x1f' +
        ModHack::ToLower( std::string( key ) );
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, IntegerLimit >::const_iterator it =
        sIntegerValues.find( lookup );
    if( it == sIntegerValues.end() || !it->second.hasValue )
    {
        return defaultValue;
    }
    return ClampInt( it->second.maximum, minimum, maximum );
}

float CustomLimitsHack::GetLimitFloat( const char* section, const char* key,
                                       float defaultValue, float minimum,
                                       float maximum )
{
    if( minimum > maximum )
    {
        const float swap = minimum;
        minimum = maximum;
        maximum = swap;
    }
    defaultValue = ClampFloat( defaultValue, minimum, maximum );
    if( section == NULL || key == NULL )
    {
        return defaultValue;
    }

    const std::string lookup =
        ModHack::ToLower( std::string( section ) ) + '\x1f' +
        ModHack::ToLower( std::string( key ) );
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, FloatLimit >::const_iterator it =
        sFloatValues.find( lookup );
    if( it == sFloatValues.end() || !it->second.hasValue )
    {
        return defaultValue;
    }
    return ClampFloat( it->second.maximum, minimum, maximum );
}

bool CustomLimitsHack::GetOptionalLimit( const char* section,
                                        const char* key, int defaultValue,
                                        int minimum, int maximum,
                                        bool mergeMinimum, int& value,
                                        bool& useOriginalValue )
{
    if( minimum > maximum )
    {
        const int swap = minimum;
        minimum = maximum;
        maximum = swap;
    }
    defaultValue = ClampInt( defaultValue, minimum, maximum );
    value = defaultValue;
    useOriginalValue = false;
    if( section == NULL || key == NULL )
    {
        return false;
    }

    const std::string lookup =
        ModHack::ToLower( std::string( section ) ) + '\x1f' +
        ModHack::ToLower( std::string( key ) );
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, IntegerLimit >::const_iterator it =
        sIntegerValues.find( lookup );
    const bool hasEntry = it != sIntegerValues.end();
    if( !hasEntry )
    {
        return false;
    }
    if( it->second.hasValue )
    {
        const int raw = mergeMinimum ? it->second.minimum
                                     : it->second.maximum;
        value = ClampInt( raw, minimum, maximum );
        useOriginalValue = false;
        return true;
    }
    if( it->second.hasBlank )
    {
        useOriginalValue = true;
        return true;
    }
    return false;
}
