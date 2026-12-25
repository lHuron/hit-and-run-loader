#include <modhacks/hacks/OverrideShaderParametersHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <p3d/shader.hpp>
#include <pddi/pddishade.hpp>

#include <cmath>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    struct ColourOverride
    {
        ColourOverride()
            : hasRed( false ), red( 255.0f ), hasGreen( false ),
              green( 255.0f ), hasBlue( false ), blue( 255.0f ),
              hasAlpha( false ), alpha( 255.0f )
        {
        }
        bool hasRed;
        float red;
        bool hasGreen;
        float green;
        bool hasBlue;
        float blue;
        bool hasAlpha;
        float alpha;
    };

    struct ParameterRule
    {
        ParameterRule() : hasValue( false ) {}
        std::string name;
        bool hasValue;
        std::string value;
        ColourOverride colour;
    };

    struct ShaderRule
    {
        std::string pattern;
        std::vector< ParameterRule > parameters;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::vector< ShaderRule > sRules;

    bool ParseFloatValue( const std::string& text, float& out )
    {
        if( text.empty() )
        {
            return false;
        }
        char* end = NULL;
        const double parsed = std::strtod( text.c_str(), &end );
        if( end == text.c_str() || *end != '\0' || !std::isfinite( parsed ) )
        {
            return false;
        }
        out = static_cast< float >( parsed );
        return true;
    }

    unsigned int ToFourCC( const std::string& name )
    {
        char chars[ 4 ] = { 0, 0, 0, 0 };
        for( std::size_t i = 0; i < 4 && i < name.size(); ++i )
        {
            char c = name[ i ];
            if( c >= 'a' && c <= 'z' )
            {
                c = static_cast< char >( c - 'a' + 'A' );
            }
            chars[ i ] = c;
        }
        return static_cast< unsigned int >(
            static_cast< unsigned char >( chars[ 0 ] ) |
            ( static_cast< unsigned int >( static_cast< unsigned char >( chars[ 1 ] ) ) << 8 ) |
            ( static_cast< unsigned int >( static_cast< unsigned char >( chars[ 2 ] ) ) << 16 ) |
            ( static_cast< unsigned int >( static_cast< unsigned char >( chars[ 3 ] ) ) << 24 ) );
    }

    bool MatchWildcard( const char* pattern, const char* text )
    {
        if( pattern == NULL || text == NULL )
        {
            return false;
        }
        const char* star = NULL;
        const char* retry = NULL;
        while( *text != '\0' )
        {
            if( *pattern == '*' )
            {
                star = pattern++;
                retry = text;
            }
            else if( *pattern == '?' ||
                     ( *pattern != '\0' &&
                       ModHack::ToLower( std::string( 1, *pattern ) ) ==
                       ModHack::ToLower( std::string( 1, *text ) ) ) )
            {
                ++pattern;
                ++text;
            }
            else if( star != NULL )
            {
                pattern = star + 1;
                text = ++retry;
            }
            else
            {
                return false;
            }
        }
        while( *pattern == '*' )
        {
            ++pattern;
        }
        return *pattern == '\0';
    }

    float ClampChannel( float value )
    {
        // Accept both 0..1 normalized channels and 0..255 byte channels.
        if( value >= 0.0f && value <= 1.0f )
        {
            value *= 255.0f;
        }
        if( value < 0.0f )
        {
            return 0.0f;
        }
        if( value > 255.0f )
        {
            return 255.0f;
        }
        return value;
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
        sRules.clear();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::OverrideShaderParameters ) )
        {
            return;
        }
        std::string xml;
        if( !MobileModLoader::GetHackFileText( "OverrideShaderParameters.xml",
                                               xml ) )
        {
            return;
        }
        ModHack::XmlTag tag;
        std::size_t pos = 0;
        int currentShader = -1;
        while( ModHack::NextXmlTag( xml, pos, tag ) )
        {
            const std::string name = ModHack::ToLower( tag.name );
            if( tag.closing )
            {
                if( name == "shader" )
                {
                    currentShader = -1;
                }
                continue;
            }
            if( name == "shader" )
            {
                ShaderRule rule;
                std::string shaderName;
                if( !ModHack::GetXmlAttribute( tag, "Name", shaderName ) ||
                    shaderName.empty() )
                {
                    rule.pattern = "*";
                }
                else
                {
                    rule.pattern = shaderName;
                }
                sRules.push_back( rule );
                if( tag.selfClosing )
                {
                    currentShader = -1;
                }
                else
                {
                    currentShader = static_cast< int >( sRules.size() ) - 1;
                }
                continue;
            }
            if( name != "parameter" || currentShader < 0 )
            {
                continue;
            }
            ParameterRule parameter;
            std::string value;
            if( ModHack::GetXmlAttribute( tag, "Name", value ) )
            {
                parameter.name = value;
            }
            if( parameter.name.empty() )
            {
                continue;
            }
            if( ModHack::GetXmlAttribute( tag, "Value", value ) )
            {
                parameter.hasValue = true;
                parameter.value = value;
            }
            const char* colourKeys[] = { "Red", "Green", "Blue", "Alpha" };
            float* colourTargets[] = {
                &parameter.colour.red, &parameter.colour.green,
                &parameter.colour.blue, &parameter.colour.alpha
            };
            bool* colourHas[] = {
                &parameter.colour.hasRed, &parameter.colour.hasGreen,
                &parameter.colour.hasBlue, &parameter.colour.hasAlpha
            };
            for( int c = 0; c < 4; ++c )
            {
                float channel = 0.0f;
                if( ModHack::GetXmlAttribute( tag, colourKeys[ c ], value ) &&
                    ParseFloatValue( value, channel ) )
                {
                    *colourHas[ c ] = true;
                    *colourTargets[ c ] = ClampChannel( channel );
                }
            }
            if( parameter.hasValue || parameter.colour.hasRed ||
                parameter.colour.hasGreen || parameter.colour.hasBlue ||
                parameter.colour.hasAlpha )
            {
                sRules[ currentShader ].parameters.push_back( parameter );
            }
        }
    }

    bool ApplyParameter( tShader* shader, const ParameterRule& parameter )
    {
        if( shader == NULL )
        {
            return false;
        }
        const unsigned int id = ToFourCC( parameter.name );
        if( id == PDDI_SP_NULL )
        {
            return false;
        }
        if( parameter.colour.hasRed || parameter.colour.hasGreen ||
            parameter.colour.hasBlue || parameter.colour.hasAlpha )
        {
            const pddiColour colour(
                static_cast< int >( parameter.colour.red + 0.5f ),
                static_cast< int >( parameter.colour.green + 0.5f ),
                static_cast< int >( parameter.colour.blue + 0.5f ),
                static_cast< int >( parameter.colour.alpha + 0.5f ) );
            shader->SetColour( id, colour );
            return true;
        }
        if( !parameter.hasValue )
        {
            return false;
        }
        const std::string lower = ModHack::ToLower( parameter.value );
        if( lower == "true" || lower == "false" )
        {
            shader->SetInt( id, lower == "true" ? 1 : 0 );
            return true;
        }
        if( lower.find( '.' ) != std::string::npos ||
            lower.find( 'e' ) != std::string::npos )
        {
            float value = 0.0f;
            if( ParseFloatValue( parameter.value, value ) )
            {
                shader->SetFloat( id, value );
                return true;
            }
            return false;
        }
        char* end = NULL;
        const long value = std::strtol( parameter.value.c_str(), &end, 10 );
        if( end != parameter.value.c_str() && *end == '\0' )
        {
            shader->SetInt( id, static_cast< int >( value ) );
            return true;
        }
        float fvalue = 0.0f;
        if( ParseFloatValue( parameter.value, fvalue ) )
        {
            shader->SetFloat( id, fvalue );
            return true;
        }
        return false;
    }
}

void OverrideShaderParametersHack::Apply( tShader* shader )
{
    if( shader == NULL )
    {
        return;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( sRules.empty() )
    {
        return;
    }
    const char* shaderName = shader->GetName();
    for( std::size_t i = 0; i < sRules.size(); ++i )
    {
        if( !MatchWildcard( sRules[ i ].pattern.c_str(), shaderName ) )
        {
            continue;
        }
        for( std::size_t j = 0; j < sRules[ i ].parameters.size(); ++j )
        {
            ApplyParameter( shader, sRules[ i ].parameters[ j ] );
        }
    }
}
