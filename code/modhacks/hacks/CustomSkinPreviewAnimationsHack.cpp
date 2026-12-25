#include <modhacks/hacks/CustomSkinPreviewAnimationsHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const int kLevelCount = 7;
    const std::size_t kMaximumAnimationNameLength = 63;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< int, std::string > sAnimationNames;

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

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sAnimationNames.clear();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomSkinPreviewAnimations ) )
        {
            return;
        }

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomSkinPreviewAnimations.ini",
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
            if( key.empty() )
            {
                continue;
            }
            char* end = NULL;
            const long level = std::strtol( key.c_str(), &end, 10 );
            if( end == key.c_str() || *end != '\0' ||
                level < 0 || level >= kLevelCount )
            {
                continue;
            }
            std::string value = entries[ i ].value;
            Trim( value );
            if( value.empty() )
            {
                continue;
            }
            if( value.size() > kMaximumAnimationNameLength )
            {
                value.erase( kMaximumAnimationNameLength );
            }
            sAnimationNames[ static_cast< int >( level ) ] = value;
        }
    }
}

std::string CustomSkinPreviewAnimationsHack::GetPreviewAnimationName(
    int levelIndex, const char* fallback )
{
    const std::string fallbackName = fallback != NULL ? fallback : "";
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return fallbackName;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomSkinPreviewAnimations ) )
    {
        return fallbackName;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< int, std::string >::const_iterator it =
        sAnimationNames.find( levelIndex );
    return it == sAnimationNames.end() ? fallbackName : it->second;
}
