#include <modhacks/hacks/CustomMissionSkipFailCountsHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const int kLevelCount = 7;
    const int kMissionCount = 10;
    const int kMaximumFailCount = 1000000;

    struct Config
    {
        Config()
            : hasGlobal( false ), global( 0 )
        {
            for( int level = 0; level < kLevelCount; ++level )
            {
                hasLevel[ level ] = false;
                levelCount[ level ] = 0;
                for( int mission = 0; mission < kMissionCount; ++mission )
                {
                    hasMission[ level ][ mission ] = false;
                    missionCount[ level ][ mission ] = 0;
                }
            }
        }

        bool hasGlobal;
        int global;
        bool hasLevel[ kLevelCount ];
        int levelCount[ kLevelCount ];
        bool hasMission[ kLevelCount ][ kMissionCount ];
        int missionCount[ kLevelCount ][ kMissionCount ];
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    Config sConfig;

    bool ParseNumber( const std::string& text, int& out )
    {
        if( text.empty() )
        {
            return false;
        }
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < -kMaximumFailCount || parsed > kMaximumFailCount )
        {
            return false;
        }
        out = static_cast< int >( parsed );
        return true;
    }

    bool ParseDigits( const std::string& text, std::size_t& pos, int& out )
    {
        int value = 0;
        bool any = false;
        while( pos < text.size() && text[ pos ] >= '0' && text[ pos ] <= '9' )
        {
            any = true;
            value = value * 10 + ( text[ pos ] - '0' );
            if( value > 1000 )
            {
                return false;
            }
            ++pos;
        }
        if( !any )
        {
            return false;
        }
        out = value;
        return true;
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
        sConfig = Config();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomMissionSkipFailCounts ) )
        {
            return;
        }

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomMissionSkipFailCounts.ini",
                                               entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].section,
                                                 "Miscellaneous" ) )
            {
                continue;
            }
            const std::string key = ModHack::ToLower( entries[ i ].key );
            int value = 0;
            if( !ParseNumber( entries[ i ].value, value ) )
            {
                continue;
            }
            if( key == "failcount" )
            {
                sConfig.hasGlobal = true;
                sConfig.global = value;
                continue;
            }
            if( key.compare( 0, 9, "failcount" ) != 0 ||
                key.size() <= 10 || key[ 9 ] != 'l' )
            {
                continue;
            }
            std::size_t pos = 10;
            int levelNumber = 0;
            if( !ParseDigits( key, pos, levelNumber ) ||
                levelNumber < 1 || levelNumber > kLevelCount )
            {
                continue;
            }
            const int level = levelNumber - 1;
            if( pos == key.size() )
            {
                sConfig.hasLevel[ level ] = true;
                sConfig.levelCount[ level ] = value;
                continue;
            }
            if( key[ pos ] != 'm' )
            {
                continue;
            }
            ++pos;
            int missionNumber = 0;
            if( !ParseDigits( key, pos, missionNumber ) || pos != key.size() )
            {
                continue;
            }
            // The launcher's key scheme uses M0..M9 on level 1 (which has a
            // mission 0) and M1..M10 on the other levels; both map to the
            // 0..9 mission slots used by the engine.
            const int mission = level == 0 ? missionNumber
                                           : missionNumber - 1;
            if( mission < 0 || mission >= kMissionCount )
            {
                continue;
            }
            sConfig.hasMission[ level ][ mission ] = true;
            sConfig.missionCount[ level ][ mission ] = value;
        }
    }
}

int CustomMissionSkipFailCountsHack::GetSkipFailCount(
    int levelIndex, int missionIndex, int fallback )
{
    if( levelIndex < 0 || levelIndex >= kLevelCount ||
        missionIndex < 0 || missionIndex >= kMissionCount )
    {
        return fallback;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomMissionSkipFailCounts ) )
    {
        return fallback;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( sConfig.hasMission[ levelIndex ][ missionIndex ] )
    {
        return sConfig.missionCount[ levelIndex ][ missionIndex ];
    }
    if( sConfig.hasLevel[ levelIndex ] )
    {
        return sConfig.levelCount[ levelIndex ];
    }
    if( sConfig.hasGlobal )
    {
        return sConfig.global;
    }
    return fallback;
}
