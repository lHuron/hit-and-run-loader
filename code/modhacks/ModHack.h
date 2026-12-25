#ifndef MODHACK_H
#define MODHACK_H

//=============================================================================
// Mod Hack helpers
//
// Shared, header-only helpers for the hack implementations in
// code/modhacks/hacks/. Each hack is independent and only reads settings
// from enabled mods through the Mobile Mod Loader API, so nothing changes
// when no mod requests it.
//=============================================================================

#include <MobileModLoader.h>

#include <p3d/plat_types.hpp>

#include <cstdlib>
#include <string>
#include <vector>

namespace ModHack
{
    // Reads a numeric hack setting and clamps it to [minimum, maximum].
    // Returns false when the setting is absent or not a valid number.
    inline bool GetFloatSetting( const char* iniFile, const char* section,
                                 const char* key, float minimum, float maximum,
                                 float& out )
    {
        return MobileModLoader::GetHackSettingFloat( iniFile, section, key,
                                                     minimum, maximum, out );
    }

    // Reads a boolean hack setting ("1"/"true"/"yes"/"on" or the negatives).
    inline bool GetBoolSetting( const char* iniFile, const char* section,
                                const char* key, bool defaultValue )
    {
        bool value = false;
        if( MobileModLoader::GetHackSettingBool( iniFile, section, key, value ) )
        {
            return value;
        }
        return defaultValue;
    }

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

    inline bool EqualsCaseInsensitive( const std::string& a,
                                       const char* b )
    {
        return ToLower( a ) == ToLower( std::string( b ? b : "" ) );
    }

    inline bool IsTruthy( const std::string& text )
    {
        std::string lower;
        lower.reserve( text.size() );
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            const char c = text[ i ];
            if( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
            {
                continue;
            }
            lower += ( c >= 'A' && c <= 'Z' )
                ? static_cast< char >( c - 'A' + 'a' ) : c;
        }
        return lower == "1" || lower == "true" || lower == "yes" ||
               lower == "on";
    }

    // Minimal XML tag scanner shared by the XML-configured hacks
    // (CustomRoadBehaviour, CustomTrafficSupport, CustomAudioSupport).
    struct XmlAttribute
    {
        std::string name;
        std::string value;
    };

    struct XmlTag
    {
        XmlTag() : closing( false ), selfClosing( false ) {}

        std::string name;
        bool closing;
        bool selfClosing;
        std::vector< XmlAttribute > attributes;
    };

    inline bool StartsWithAscii( const std::string& text, std::size_t pos,
                                 const char* prefix )
    {
        for( std::size_t i = 0; prefix[ i ] != '\0'; ++i )
        {
            if( pos + i >= text.size() || text[ pos + i ] != prefix[ i ] )
            {
                return false;
            }
        }
        return true;
    }

    inline bool NextXmlTag( const std::string& xml, std::size_t& pos,
                            XmlTag& tag )
    {
        tag = XmlTag();
        while( pos < xml.size() )
        {
            const std::size_t open = xml.find( '<', pos );
            if( open == std::string::npos )
            {
                pos = xml.size();
                return false;
            }
            pos = open;
            if( StartsWithAscii( xml, pos, "<!--" ) )
            {
                const std::size_t end = xml.find( "-->", pos + 4 );
                pos = end == std::string::npos ? xml.size() : end + 3;
                continue;
            }
            if( StartsWithAscii( xml, pos, "<?" ) )
            {
                const std::size_t end = xml.find( "?>", pos + 2 );
                pos = end == std::string::npos ? xml.size() : end + 2;
                continue;
            }
            if( StartsWithAscii( xml, pos, "<!" ) )
            {
                const std::size_t end = xml.find( '>', pos + 2 );
                pos = end == std::string::npos ? xml.size() : end + 1;
                continue;
            }
            break;
        }
        if( pos >= xml.size() || xml[ pos ] != '<' )
        {
            return false;
        }

        ++pos;
        if( pos < xml.size() && xml[ pos ] == '/' )
        {
            tag.closing = true;
            ++pos;
        }
        while( pos < xml.size() && ( xml[ pos ] == ' ' || xml[ pos ] == '\t' ||
                                     xml[ pos ] == '\r' || xml[ pos ] == '\n' ) )
        {
            ++pos;
        }
        const std::size_t nameStart = pos;
        while( pos < xml.size() )
        {
            const char c = xml[ pos ];
            if( c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
                c == '/' || c == '>' )
            {
                break;
            }
            tag.name += c;
            ++pos;
        }
        if( pos == nameStart )
        {
            // Skip malformed tag up to the next '>'.
            const std::size_t end = xml.find( '>', pos );
            pos = end == std::string::npos ? xml.size() : end + 1;
            return NextXmlTag( xml, pos, tag );
        }

        while( pos < xml.size() )
        {
            while( pos < xml.size() &&
                   ( xml[ pos ] == ' ' || xml[ pos ] == '\t' ||
                     xml[ pos ] == '\r' || xml[ pos ] == '\n' ) )
            {
                ++pos;
            }
            if( pos >= xml.size() )
            {
                return false;
            }
            if( xml[ pos ] == '>' )
            {
                ++pos;
                return true;
            }
            if( xml[ pos ] == '/' )
            {
                ++pos;
                if( pos < xml.size() && xml[ pos ] == '>' )
                {
                    tag.selfClosing = true;
                    ++pos;
                    return true;
                }
                continue;
            }
            XmlAttribute attribute;
            while( pos < xml.size() &&
                   xml[ pos ] != '=' && xml[ pos ] != '>' &&
                   xml[ pos ] != ' ' && xml[ pos ] != '/' &&
                   xml[ pos ] != '\t' && xml[ pos ] != '\r' &&
                   xml[ pos ] != '\n' )
            {
                attribute.name += xml[ pos++ ];
            }
            while( pos < xml.size() &&
                   ( xml[ pos ] == ' ' || xml[ pos ] == '\t' ||
                     xml[ pos ] == '\r' || xml[ pos ] == '\n' ) )
            {
                ++pos;
            }
            if( pos < xml.size() && xml[ pos ] == '=' )
            {
                ++pos;
                while( pos < xml.size() &&
                       ( xml[ pos ] == ' ' || xml[ pos ] == '\t' ||
                         xml[ pos ] == '\r' || xml[ pos ] == '\n' ) )
                {
                    ++pos;
                }
                if( pos < xml.size() && ( xml[ pos ] == '"' ||
                                          xml[ pos ] == '\'' ) )
                {
                    const char quote = xml[ pos++ ];
                    while( pos < xml.size() && xml[ pos ] != quote )
                    {
                        attribute.value += xml[ pos++ ];
                    }
                    if( pos < xml.size() )
                    {
                        ++pos;
                    }
                }
                else
                {
                    while( pos < xml.size() && xml[ pos ] != ' ' &&
                           xml[ pos ] != '>' && xml[ pos ] != '/' &&
                           xml[ pos ] != '\t' && xml[ pos ] != '\r' &&
                           xml[ pos ] != '\n' )
                    {
                        attribute.value += xml[ pos++ ];
                    }
                }
            }
            if( !attribute.name.empty() )
            {
                tag.attributes.push_back( attribute );
            }
        }
        return false;
    }

    inline bool GetXmlAttribute( const XmlTag& tag, const char* name,
                                 std::string& value )
    {
        for( std::size_t i = 0; i < tag.attributes.size(); ++i )
        {
            if( EqualsCaseInsensitive( tag.attributes[ i ].name, name ) )
            {
                value = tag.attributes[ i ].value;
                return true;
            }
        }
        value.clear();
        return false;
    }

    inline bool ParseXmlBool( const std::string& value, bool& out )
    {
        const std::string lower = ToLower( value );
        if( lower == "true" || lower == "1" || lower == "yes" )
        {
            out = true;
            return true;
        }
        if( lower == "false" || lower == "0" || lower == "no" )
        {
            out = false;
            return true;
        }
        return false;
    }

    // Decodes UTF-8 into the engine's P3D_UNICODE representation. On 16-bit
    // builds (the current platform headers) non-BMP code points become
    // surrogate pairs.
    inline std::vector< P3D_UNICODE > Utf8ToUnicode( const std::string& text )
    {
        std::vector< P3D_UNICODE > out;
        std::size_t position = 0;
        while( position < text.size() )
        {
            const unsigned char lead =
                static_cast< unsigned char >( text[ position++ ] );
            unsigned int codepoint = lead;
            int extra = 0;
            if( ( lead & 0xE0 ) == 0xC0 )
            {
                extra = 1;
                codepoint = lead & 0x1Fu;
            }
            else if( ( lead & 0xF0 ) == 0xE0 )
            {
                extra = 2;
                codepoint = lead & 0x0Fu;
            }
            else if( ( lead & 0xF8 ) == 0xF0 )
            {
                extra = 3;
                codepoint = lead & 0x07u;
            }
            else if( lead >= 0x80 )
            {
                codepoint = 0xFFFD; // stray continuation byte
            }

            for( int i = 0; i < extra; ++i )
            {
                if( position >= text.size() )
                {
                    codepoint = 0xFFFD;
                    break;
                }
                const unsigned char continuation =
                    static_cast< unsigned char >( text[ position++ ] );
                codepoint = ( codepoint << 6 ) | ( continuation & 0x3Fu );
            }

            if( sizeof( P3D_UNICODE ) == 2 && codepoint > 0xFFFF )
            {
                const unsigned int value = codepoint - 0x10000;
                out.push_back( static_cast< P3D_UNICODE >( 0xD800 + ( value >> 10 ) ) );
                out.push_back( static_cast< P3D_UNICODE >( 0xDC00 + ( value & 0x3FF ) ) );
            }
            else
            {
                out.push_back( static_cast< P3D_UNICODE >( codepoint ) );
            }
        }
        return out;
    }
}

#endif // MODHACK_H
