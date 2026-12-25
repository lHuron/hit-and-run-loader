#include <modhacks/hacks/CustomBonusMissionSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <p3d/entity.hpp>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< tUID, int > sMissionIndices;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sMissionIndices.clear();

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomBonusMissionSupport.ini",
                                              entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( ModHack::ToLower( entries[ i ].section ) !=
                "streetraceintrodialoguemissionindex" )
            {
                continue;
            }
            if( entries[ i ].key.empty() || entries[ i ].value.empty() )
            {
                continue;
            }
            char* end = NULL;
            const long parsed = std::strtol( entries[ i ].value.c_str(), &end, 10 );
            if( end == entries[ i ].value.c_str() || *end != '\0' ||
                parsed < 0 || parsed > 12 )
            {
                continue;
            }
            sMissionIndices[ tEntity::MakeUID( entries[ i ].key.c_str() ) ] =
                static_cast< int >( parsed );
        }
    }
}

bool CustomBonusMissionSupportHack::GetStreetRaceIntroMissionIndex(
    tUID characterUID, int& missionIndex )
{
    missionIndex = -1;
    if( characterUID == static_cast< tUID >( 0 ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< tUID, int >::const_iterator it =
        sMissionIndices.find( characterUID );
    if( it == sMissionIndices.end() )
    {
        return false;
    }
    missionIndex = it->second;
    return true;
}
