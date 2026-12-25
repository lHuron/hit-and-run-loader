#include <modhacks/hacks/CustomRewardQuestSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <data/customsavedata.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const int kLevelCount = 7;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< std::string, bool > sShowQuestComplete;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sShowQuestComplete.clear();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomRewardQuestSupport ) )
        {
            return;
        }

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries(
                "CustomRewardQuestSupport.ini", entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].section,
                                                 "ShowQuestComplete" ) )
            {
                continue;
            }
            const std::string key = ModHack::ToLower( entries[ i ].key );
            if( key.empty() )
            {
                continue;
            }
            sShowQuestComplete[ key ] =
                ModHack::IsTruthy( entries[ i ].value );
        }
    }

    bool ValidLevelIndex( int levelIndex )
    {
        return levelIndex >= 0 && levelIndex < kLevelCount;
    }

    std::string BustedKey( int levelIndex )
    {
        return std::string( "CustomRewardQuestSupport/busted." ) +
               std::to_string( levelIndex );
    }
}

bool CustomRewardQuestSupportHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::CustomRewardQuestSupport );
}

bool CustomRewardQuestSupportHack::ShouldShowQuestComplete(
    const char* questName )
{
    if( questName == NULL || questName[ 0 ] == '\0' ||
        !IsEnabled() )
    {
        return false;
    }
    const std::string key = ModHack::ToLower( std::string( questName ) );
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, bool >::const_iterator it =
        sShowQuestComplete.find( key );
    return it != sShowQuestComplete.end() && it->second;
}

int CustomRewardQuestSupportHack::GetBustedCount( int levelIndex )
{
    if( !ValidLevelIndex( levelIndex ) )
    {
        return 0;
    }
    std::string value;
    if( !CustomSaveData::GetValue( BustedKey( levelIndex ).c_str(), value ) )
    {
        return 0;
    }
    char* end = NULL;
    const long count = std::strtol( value.c_str(), &end, 10 );
    if( end == value.c_str() || count < 0 )
    {
        return 0;
    }
    return static_cast< int >( count );
}

void CustomRewardQuestSupportHack::IncrementBusted( int levelIndex )
{
    if( !ValidLevelIndex( levelIndex ) || !IsEnabled() )
    {
        return;
    }
    const int count = GetBustedCount( levelIndex ) + 1;
    CustomSaveData::SetValue( BustedKey( levelIndex ).c_str(),
                              std::to_string( count ) );
}
