#include <modhacks/hacks/CustomTextHack.h>

#include <modhacks/ModHack.h>
#include <modhacks/ModHackManager.h>

#include <mission/gameplaymanager.h>
#include <gameflow/gameflow.h>
#include <contexts/contextenum.h>

#include <cstdio>
#include <utility>

std::mutex CustomTextHack::sMutex;
// Forces the first lookup to sync with the published content.
unsigned long long CustomTextHack::sRevision = ~0ull;
std::string CustomTextHack::sLanguage( "English" );
CustomTextHack::OverrideMap CustomTextHack::sCache;
std::vector< CustomTextHack::OverrideMap > CustomTextHack::sRetired;

void CustomTextHack::SetLanguage( const char* language )
{
    const std::string next = ( language != NULL && language[ 0 ] != '\0' )
        ? std::string( language )
        : std::string( "English" );

    std::lock_guard< std::mutex > lock( sMutex );
    if( next == sLanguage )
    {
        return;
    }
    sLanguage = next;
    if( !sCache.empty() )
    {
        sRetired.push_back( std::move( sCache ) );
    }
    sCache.clear();
}

P3D_UNICODE* CustomTextHack::GetOverride( const char* stringID )
{
    if( stringID == NULL || stringID[ 0 ] == '\0' )
    {
        return NULL;
    }

    std::lock_guard< std::mutex > lock( sMutex );

    const unsigned long long revision = MobileModLoader::GetModContentRevision();
    if( revision != sRevision )
    {
        if( !sCache.empty() )
        {
            sRetired.push_back( std::move( sCache ) );
        }
        sCache.clear();
        sRevision = revision;
    }

    // CustomText supports global, per-level (CustomTextL<n>) and per-mission
    // (CustomTextL<n>M<m>) sections. Only apply them during gameplay/pause.
    int levelNumber = 0;
    int missionNumber = 0;
    GameplayManager* gameplay = GameplayManager::GetInstance();
    GameFlow* flow = GetGameFlow();
    if( gameplay != NULL && flow != NULL &&
        ( flow->GetCurrentContext() == CONTEXT_GAMEPLAY ||
          flow->GetCurrentContext() == CONTEXT_PAUSE ) )
    {
        const int level = static_cast< int >( gameplay->GetCurrentLevelIndex() );
        const int mission = gameplay->GetCurrentMissionIndex();
        if( level >= 0 )
        {
            levelNumber = level + 1;
        }
        if( mission >= 0 )
        {
            missionNumber = mission + 1;
        }
    }

    char scopeKey[ 96 ];
    std::snprintf( scopeKey, sizeof( scopeKey ), "%d:%d:%s",
                   levelNumber, missionNumber, stringID );
    const std::string key( scopeKey );
    OverrideMap::iterator found = sCache.find( key );
    if( found == sCache.end() )
    {
        std::vector< P3D_UNICODE > wide;
        std::string utf8;
        if( MobileModLoader::GetCustomTextOverrideForScope(
                sLanguage, levelNumber, missionNumber, stringID, utf8 ) )
        {
            wide = ModHack::Utf8ToUnicode( utf8 );
            if( !wide.empty() )
            {
                wide.push_back( 0 ); // NUL terminated for the text renderer
            }
        }
        found = sCache.insert( std::make_pair( key, wide ) ).first;
    }

    if( found->second.empty() )
    {
        return NULL;
    }
    return &found->second[ 0 ];
}
