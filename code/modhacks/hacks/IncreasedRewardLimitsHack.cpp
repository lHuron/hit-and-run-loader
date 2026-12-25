#include <modhacks/hacks/IncreasedRewardLimitsHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const int kDefaultExpandedPreviewLimit = 200;
    const int kMaximumPreviewLimit = 1024;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sHasSkinLimit = false;
    int sSkinLimit = kDefaultExpandedPreviewLimit;

    bool ParsePositive( const std::string& text, int& out )
    {
        if( text.empty() )
        {
            return false;
        }
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' || parsed <= 0 )
        {
            return false;
        }
        out = parsed > kMaximumPreviewLimit
            ? kMaximumPreviewLimit : static_cast< int >( parsed );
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
        sHasSkinLimit = false;
        sSkinLimit = kDefaultExpandedPreviewLimit;

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::IncreasedRewardLimits ) )
        {
            return;
        }

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "IncreasedRewardLimits.ini",
                                               entries ) ||
            entries.empty() )
        {
            // FTSIY and some launcher versions use the singular spelling.
            if( !MobileModLoader::GetHackEntries( "IncreasedRewardsLimit.ini",
                                                   entries ) )
            {
                return;
            }
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].section,
                                                 "Previews" ) ||
                !ModHack::EqualsCaseInsensitive( entries[ i ].key,
                                                 "SkinLimit" ) )
            {
                continue;
            }
            int limit = 0;
            if( ParsePositive( entries[ i ].value, limit ) )
            {
                sHasSkinLimit = true;
                sSkinLimit = limit;
            }
        }
    }
}

bool IncreasedRewardLimitsHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::IncreasedRewardLimits );
}

int IncreasedRewardLimitsHack::GetPreviewSkinLimit( int fallback )
{
    if( fallback < 1 )
    {
        fallback = 1;
    }
    if( fallback > kMaximumPreviewLimit )
    {
        fallback = kMaximumPreviewLimit;
    }
    if( !IsEnabled() )
    {
        return fallback;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sHasSkinLimit ? sSkinLimit : kDefaultExpandedPreviewLimit;
}
