#include <modhacks/hacks/BugFixesHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< std::string, bool > sValues;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sValues.clear();
        sRevision = revision;

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "BugFixes.ini", entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            sValues[ ModHack::ToLower( entries[ i ].key ) ] =
                ModHack::IsTruthy( entries[ i ].value );
        }
        // The launcher metadata calls this NoVehicleSpringAudio; some mods
        // still write the older NoAirVentAudio spelling.
        const std::map< std::string, bool >::const_iterator airVent =
            sValues.find( "noairventaudio" );
        if( airVent != sValues.end() &&
            sValues.find( "novehiclespringaudio" ) == sValues.end() )
        {
            sValues[ "novehiclespringaudio" ] = airVent->second;
        }
    }
}

bool BugFixesHack::IsEnabled( const char* key )
{
    if( key == NULL || key[ 0 ] == '\0' )
    {
        return false;
    }
    // Bug Fixes is a selectable built-in toggle (enabled by default, matching
    // the launcher metadata Enabled=1). Turning it off leaves the original
    // engine behaviour untouched.
    if( !MobileModLoader::IsBuiltinHackEnabled( ModHackIds::BugFixes, true ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::string lower = ModHack::ToLower( key );
    const std::map< std::string, bool >::const_iterator it =
        sValues.find( lower );
    if( it != sValues.end() )
    {
        return it->second;
    }
    // Defaults when no enabled mod provides BugFixes.ini. Most fixes are on
    // by default in the launcher metadata; these three are Default=0.
    if( lower == "fixzoneonloadonexitcrash" ||
        lower == "fixcardeletedwhileloadingconfilecrash" ||
        lower == "roadarrowpathitemlimitincludeintersectioncount" )
    {
        return false;
    }
    return true;
}
