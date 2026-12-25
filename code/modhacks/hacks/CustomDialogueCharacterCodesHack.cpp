#include <modhacks/hacks/CustomDialogueCharacterCodesHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <p3d/entity.hpp>

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< tUID, tUID > sNongenericOutfits;
    std::map< std::string, tUID > sCodeToUID;
    std::map< tUID, std::string > sUIDToCode;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sNongenericOutfits.clear();
        sCodeToUID.clear();
        sUIDToCode.clear();

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetMergedHackEntries(
                "CustomDialogueCharacterCodes.ini", entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const std::string section = ModHack::ToLower( entries[ i ].section );
            if( section == "nongenericoutfits" )
            {
                if( entries[ i ].key.empty() || entries[ i ].value.empty() )
                {
                    continue;
                }
                const tUID source = tEntity::MakeUID( entries[ i ].key.c_str() );
                const tUID target = tEntity::MakeUID( entries[ i ].value.c_str() );
                sNongenericOutfits[ source ] = target;
            }
            else if( section == "charactercodes" )
            {
                if( entries[ i ].key.empty() || entries[ i ].value.empty() )
                {
                    continue;
                }
                const tUID uid = tEntity::MakeUID( entries[ i ].key.c_str() );
                const std::string codeLower =
                    ModHack::ToLower( entries[ i ].value );
                sCodeToUID[ codeLower ] = uid;
                sUIDToCode[ uid ] = entries[ i ].value;
            }
        }
    }
}

tUID CustomDialogueCharacterCodesHack::ResolveNongenericOutfit(
    tUID characterUID )
{
    if( characterUID == static_cast< tUID >( 0 ) )
    {
        return static_cast< tUID >( 0 );
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< tUID, tUID >::const_iterator it =
        sNongenericOutfits.find( characterUID );
    return it == sNongenericOutfits.end() ? static_cast< tUID >( 0 )
                                          : it->second;
}

tUID CustomDialogueCharacterCodesHack::GetCharacterUIDForCode(
    const char* code )
{
    if( code == NULL || code[ 0 ] == '\0' )
    {
        return static_cast< tUID >( 0 );
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, tUID >::const_iterator it =
        sCodeToUID.find( ModHack::ToLower( std::string( code ) ) );
    return it == sCodeToUID.end() ? static_cast< tUID >( 0 ) : it->second;
}

bool CustomDialogueCharacterCodesHack::GetCharacterCodeForUID(
    tUID characterUID, std::string& code )
{
    code.clear();
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< tUID, std::string >::const_iterator it =
        sUIDToCode.find( characterUID );
    if( it == sUIDToCode.end() )
    {
        return false;
    }
    code = it->second;
    return true;
}
