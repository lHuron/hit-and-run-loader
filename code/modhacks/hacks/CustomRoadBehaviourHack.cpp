#include <modhacks/hacks/CustomRoadBehaviourHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>

namespace
{
    struct RoadBehaviour
    {
        RoadBehaviour()
            : disableTrafficGroundSnapping( false ),
              hasUTurnTolerance( false ), uTurnTolerance( 0.05f )
        {
        }

        bool disableTrafficGroundSnapping;
        bool hasUTurnTolerance;
        float uTurnTolerance;
    };

    // level -> lowercased road name -> behaviour
    typedef std::map< std::string, RoadBehaviour > RoadMap;
    typedef std::map< int, RoadMap > LevelMap;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    LevelMap sConfig;

    void ParseXml( const std::string& xml )
    {
        std::size_t pos = 0;
        ModHack::XmlTag tag;
        int currentLevel = -1;
        std::string currentRoad;
        while( ModHack::NextXmlTag( xml, pos, tag ) )
        {
            const std::string name = ModHack::ToLower( tag.name );
            if( name == "level" )
            {
                if( tag.closing )
                {
                    currentLevel = -1;
                    currentRoad.clear();
                }
                else
                {
                    std::string indexText;
                    if( ModHack::GetXmlAttribute( tag, "Index", indexText ) )
                    {
                        const int index = std::atoi( indexText.c_str() );
                        if( index >= 0 && index < 7 )
                        {
                            currentLevel = index;
                        }
                    }
                }
            }
            else if( name == "road" )
            {
                if( tag.closing )
                {
                    currentRoad.clear();
                }
                else
                {
                    ModHack::GetXmlAttribute( tag, "Name", currentRoad );
                    currentRoad = ModHack::ToLower( currentRoad );
                }
            }
            else if( name == "behaviour" && !tag.closing && currentLevel >= 0 )
            {
                std::string behaviourName;
                std::string valueText;
                if( !ModHack::GetXmlAttribute( tag, "Name", behaviourName ) ||
                    !ModHack::GetXmlAttribute( tag, "Value", valueText ) )
                {
                    continue;
                }
                const std::string behaviourLower =
                    ModHack::ToLower( behaviourName );
                RoadBehaviour& road = sConfig[ currentLevel ][ currentRoad ];
                if( behaviourLower == "disabletrafficgroundsnapping" )
                {
                    bool enabled = false;
                    if( ModHack::ParseXmlBool( valueText, enabled ) )
                    {
                        road.disableTrafficGroundSnapping = enabled;
                    }
                }
                else if( behaviourLower == "uturntolerance" )
                {
                    char* end = NULL;
                    const double parsed = std::strtod( valueText.c_str(), &end );
                    if( end != valueText.c_str() && *end == '\0' )
                    {
                        float tolerance = static_cast< float >( parsed );
                        if( tolerance < 0.0f )
                        {
                            tolerance = 0.0f;
                        }
                        if( tolerance > 1.0f )
                        {
                            tolerance = 1.0f;
                        }
                        road.hasUTurnTolerance = true;
                        road.uTurnTolerance = tolerance;
                    }
                }
            }
        }
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sConfig.clear();
        sRevision = revision;

        std::string xml;
        if( !MobileModLoader::GetHackFileText( "CustomRoadBehaviour.xml", xml ) )
        {
            return;
        }
        ParseXml( xml );
    }
}

bool CustomRoadBehaviourHack::DisableTrafficGroundSnapping(
    int levelIndex, const char* roadName )
{
    if( levelIndex < 0 || levelIndex >= 7 || roadName == NULL ||
        roadName[ 0 ] == '\0' )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const LevelMap::const_iterator level = sConfig.find( levelIndex );
    if( level == sConfig.end() )
    {
        return false;
    }
    const RoadMap::const_iterator road =
        level->second.find( ModHack::ToLower( roadName ) );
    return road != level->second.end() &&
           road->second.disableTrafficGroundSnapping;
}

float CustomRoadBehaviourHack::GetUTurnTolerance(
    int levelIndex, const char* roadName, float defaultTolerance )
{
    if( levelIndex < 0 || levelIndex >= 7 || roadName == NULL ||
        roadName[ 0 ] == '\0' )
    {
        return defaultTolerance;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const LevelMap::const_iterator level = sConfig.find( levelIndex );
    if( level == sConfig.end() )
    {
        return defaultTolerance;
    }
    const std::string roadKey = ModHack::ToLower( roadName );
    RoadMap::const_iterator road = level->second.find( roadKey );
    if( road != level->second.end() && road->second.hasUTurnTolerance )
    {
        return road->second.uTurnTolerance;
    }
    // A level-wide behaviour uses the empty road name.
    road = level->second.find( std::string() );
    if( road != level->second.end() && road->second.hasUTurnTolerance )
    {
        return road->second.uTurnTolerance;
    }
    return defaultTolerance;
}
