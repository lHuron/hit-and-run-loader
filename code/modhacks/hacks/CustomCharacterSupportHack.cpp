#include <modhacks/hacks/CustomCharacterSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cmath>
#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    struct CharacterConfig
    {
        CharacterConfig()
            : blendModeSupport( false ), isLisa( false ),
              hasIsLisa( false ), isMarge( false ), hasIsMarge( false )
        {
        }
        bool blendModeSupport;
        bool isLisa;
        bool hasIsLisa;
        bool isMarge;
        bool hasIsMarge;
        std::vector< float > idleWeights;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< std::string, CharacterConfig > sCharacters;

    bool NormalizeName( const char* name, std::string& out )
    {
        if( name == NULL || name[ 0 ] == '\0' )
        {
            return false;
        }
        std::string value = ModHack::ToLower( std::string( name ) );
        // Some callers pass a .p3d filename; sections use the bare name.
        const std::size_t slash = value.find_last_of( "/\\" );
        if( slash != std::string::npos )
        {
            value.erase( 0, slash + 1 );
        }
        if( value.size() > 4 &&
            value.compare( value.size() - 4, 4, ".p3d" ) == 0 )
        {
            value.erase( value.size() - 4 );
        }
        out = value;
        return !out.empty();
    }

    bool ParseBool( const std::string& text, bool& out )
    {
        const std::string lower = ModHack::ToLower( text );
        if( lower == "1" || lower == "true" || lower == "yes" ||
            lower == "on" )
        {
            out = true;
            return true;
        }
        if( lower == "0" || lower == "false" || lower == "no" ||
            lower == "off" )
        {
            out = false;
            return true;
        }
        return false;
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
        sCharacters.clear();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomCharacterSupport ) )
        {
            return;
        }
        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomCharacterSupport.ini",
                                               entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            std::string section;
            if( !NormalizeName( entries[ i ].section.c_str(), section ) )
            {
                continue;
            }
            const std::string key = ModHack::ToLower( entries[ i ].key );
            CharacterConfig& config = sCharacters[ section ];
            if( key == "blendmodesupport" )
            {
                bool value = false;
                if( ParseBool( entries[ i ].value, value ) )
                {
                    config.blendModeSupport = value;
                }
            }
            else if( key == "islisa" )
            {
                bool value = false;
                if( ParseBool( entries[ i ].value, value ) )
                {
                    config.isLisa = value;
                    config.hasIsLisa = true;
                }
            }
            else if( key == "ismarge" )
            {
                bool value = false;
                if( ParseBool( entries[ i ].value, value ) )
                {
                    config.isMarge = value;
                    config.hasIsMarge = true;
                }
            }
            else if( key == "idleanimationweight" )
            {
                const std::string text = entries[ i ].value;
                if( text.empty() )
                {
                    continue;
                }
                char* end = NULL;
                const double parsed = std::strtod( text.c_str(), &end );
                if( end == text.c_str() || *end != '\0' ||
                    !std::isfinite( parsed ) || parsed <= 0.0 )
                {
                    continue;
                }
                config.idleWeights.push_back( static_cast< float >( parsed ) );
            }
        }
    }

    const CharacterConfig* FindConfig( const std::string& name )
    {
        const std::map< std::string, CharacterConfig >::const_iterator it =
            sCharacters.find( name );
        return it == sCharacters.end() ? NULL : &it->second;
    }
}

bool CustomCharacterSupportHack::GetBlendModeSupport(
    const char* characterName )
{
    std::string name;
    if( !NormalizeName( characterName, name ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const CharacterConfig* config = FindConfig( name );
    return config != NULL && config->blendModeSupport;
}

bool CustomCharacterSupportHack::GetIsLisa( const char* characterName,
                                            bool fallback )
{
    std::string name;
    if( !NormalizeName( characterName, name ) )
    {
        return fallback;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const CharacterConfig* config = FindConfig( name );
    return ( config != NULL && config->hasIsLisa ) ? config->isLisa : fallback;
}

bool CustomCharacterSupportHack::GetIsMarge( const char* characterName,
                                             bool fallback )
{
    std::string name;
    if( !NormalizeName( characterName, name ) )
    {
        return fallback;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const CharacterConfig* config = FindConfig( name );
    return ( config != NULL && config->hasIsMarge ) ? config->isMarge : fallback;
}

int CustomCharacterSupportHack::GetIdleAnimationWeights(
    const char* characterName, float* out, int maxOut )
{
    if( out == NULL || maxOut <= 0 )
    {
        return 0;
    }
    std::string name;
    if( !NormalizeName( characterName, name ) )
    {
        return 0;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const CharacterConfig* config = FindConfig( name );
    if( config == NULL || config->idleWeights.empty() )
    {
        return 0;
    }
    const int count = config->idleWeights.size() < static_cast< std::size_t >( maxOut )
        ? static_cast< int >( config->idleWeights.size() ) : maxOut;
    for( int i = 0; i < count; ++i )
    {
        out[ i ] = config->idleWeights[ i ];
    }
    return count;
}
