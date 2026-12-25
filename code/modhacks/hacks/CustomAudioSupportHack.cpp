#include <modhacks/hacks/CustomAudioSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sHasMusicRate = false;
    int sMusicRate = 0;
    std::map< std::string, int > sInteriorEvents;
    std::map< int, int > sLevelAmbience;
    std::map< int, std::map< int, int > > sMissionAmbience;

    bool ParseIndex( const std::string& text, int minimum, int maximum,
                     int& out )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < minimum || parsed > maximum )
        {
            return false;
        }
        out = static_cast< int >( parsed );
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
        sHasMusicRate = false;
        sMusicRate = 0;
        sInteriorEvents.clear();
        sLevelAmbience.clear();
        sMissionAmbience.clear();

        std::string xml;
        if( !MobileModLoader::GetHackFileText( "CustomAudioSupport.xml",
                                               xml ) )
        {
            return;
        }
        ModHack::XmlTag tag;
        std::size_t pos = 0;
        int currentLevel = -1;
        while( ModHack::NextXmlTag( xml, pos, tag ) )
        {
            const std::string name = ModHack::ToLower( tag.name );
            if( tag.closing )
            {
                if( name == "level" )
                {
                    currentLevel = -1;
                }
                continue;
            }
            std::string value;
            if( name == "customaudiosupport" )
            {
                int rate = 0;
                if( ModHack::GetXmlAttribute( tag, "MusicSamplingRate",
                                              value ) &&
                    ParseIndex( value, 8000, 48000, rate ) )
                {
                    sHasMusicRate = true;
                    sMusicRate = rate;
                }
            }
            else if( name == "interior" )
            {
                std::string interiorName;
                int eventIndex = 0;
                if( ModHack::GetXmlAttribute( tag, "Name", interiorName ) &&
                    !interiorName.empty() &&
                    ModHack::GetXmlAttribute( tag, "MusicEventIndex",
                                              value ) &&
                    ParseIndex( value, 0, 127, eventIndex ) )
                {
                    sInteriorEvents[ ModHack::ToLower( interiorName ) ] =
                        eventIndex;
                }
            }
            else if( name == "level" )
            {
                int levelNumber = 0;
                if( ModHack::GetXmlAttribute( tag, "Number", value ) &&
                    ParseIndex( value, 1, 7, levelNumber ) )
                {
                    currentLevel = levelNumber;
                    int ambience = 0;
                    if( ModHack::GetXmlAttribute(
                            tag, "StartAmbienceEventIndex", value ) &&
                        ParseIndex( value, 0, 127, ambience ) )
                    {
                        sLevelAmbience[ levelNumber ] = ambience;
                    }
                }
                else
                {
                    currentLevel = -1;
                }
                if( tag.selfClosing )
                {
                    currentLevel = -1;
                }
            }
            else if( name == "mission" && currentLevel > 0 )
            {
                int missionIndex = 0;
                int ambience = 0;
                if( ModHack::GetXmlAttribute( tag, "Index", value ) &&
                    ParseIndex( value, 0, 8, missionIndex ) &&
                    ModHack::GetXmlAttribute(
                        tag, "StartAmbienceEventIndex", value ) &&
                    ParseIndex( value, 0, 127, ambience ) )
                {
                    sMissionAmbience[ currentLevel ][ missionIndex ] = ambience;
                }
            }
        }
    }
}

int CustomAudioSupportHack::GetMusicSamplingRate( int fallback )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sHasMusicRate ? sMusicRate : fallback;
}

int CustomAudioSupportHack::GetInteriorMusicEventIndex(
    const char* interiorName, int fallbackIndex )
{
    if( interiorName == NULL || interiorName[ 0 ] == '\0' )
    {
        return fallbackIndex;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, int >::const_iterator it =
        sInteriorEvents.find( ModHack::ToLower( std::string( interiorName ) ) );
    return it == sInteriorEvents.end() ? fallbackIndex : it->second;
}

int CustomAudioSupportHack::GetStartAmbienceEventIndex(
    int levelNumber, int missionIndex, int fallbackEvent )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< int, std::map< int, int > >::const_iterator level =
        sMissionAmbience.find( levelNumber );
    if( level != sMissionAmbience.end() )
    {
        const std::map< int, int >::const_iterator mission =
            level->second.find( missionIndex );
        if( mission != level->second.end() )
        {
            return mission->second;
        }
    }
    const std::map< int, int >::const_iterator ambience =
        sLevelAmbience.find( levelNumber );
    return ambience == sLevelAmbience.end() ? fallbackEvent
                                            : ambience->second;
}
