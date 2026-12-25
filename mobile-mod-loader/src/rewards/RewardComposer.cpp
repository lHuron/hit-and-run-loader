#include "RewardComposer.h"

#include "util/PathUtils.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>

namespace MobileModLoader
{
    namespace
    {
        std::string NormalizeLine( std::string line )
        {
            while( !line.empty() &&
                   std::isspace( static_cast< unsigned char >( line[ line.size() - 1 ] ) ) )
            {
                line.erase( line.size() - 1 );
            }
            if( !line.empty() && line[ line.size() - 1 ] != ';' )
            {
                line += ';';
            }
            return line;
        }

        void AppendLine( std::vector< std::string >& lines,
                         std::set< std::string >& emitted,
                         const std::string& raw )
        {
            const std::string line = NormalizeLine( raw );
            if( line.empty() || !emitted.insert( line ).second )
            {
                return;
            }
            lines.push_back( line );
        }
    }

    bool RewardComposer::IsSelfContained( const RewardScript& script )
    {
        bool defaultSkin[ 8 ] = { false };
        bool defaultCar[ 8 ] = { false };
        const std::vector< RewardCommand >& commands = script.GetCommands();
        for( std::size_t i = 0; i < commands.size(); ++i )
        {
            const RewardCommand& command = commands[ i ];
            if( command.kind != RewardCommand::Kind::BindReward ||
                command.level < 1 || command.level > 7 )
            {
                continue;
            }
            if( command.questType == "defaultskin" )
            {
                defaultSkin[ command.level ] = true;
            }
            else if( command.questType == "defaultcar" )
            {
                defaultCar[ command.level ] = true;
            }
        }
        for( int level = 1; level <= 7; ++level )
        {
            if( !defaultSkin[ level ] || !defaultCar[ level ] )
            {
                return false;
            }
        }
        return true;
    }

    RewardComposition::RewardComposition()
        : complete( false ), publishable( false ),
          baseOrigin( RewardBaseOrigin::Unknown )
    {
    }

    const char* BaseOriginName( RewardBaseOrigin origin )
    {
        switch( origin )
        {
        case RewardBaseOrigin::OriginalGame: return "OriginalGame";
        case RewardBaseOrigin::ModProvided:  return "ModProvided";
        default:                             return "Unknown";
        }
    }

    void RewardComposer::Clear()
    {
        m_BaseText.clear();
        m_BaseSource.clear();
        m_BaseOrigin = RewardBaseOrigin::Unknown;
        m_ModScripts.clear();
    }

    void RewardComposer::SetBaseScript( const std::string& text,
                                        const std::string& sourceName,
                                        RewardBaseOrigin origin )
    {
        m_BaseText = text;
        m_BaseSource = sourceName;
        m_BaseOrigin = origin;
    }

    void RewardComposer::AddModScript( const std::string& modFileName,
                                       int priority,
                                       const std::string& sourcePath,
                                       const std::string& text )
    {
        ModScript script;
        script.modFileName = modFileName;
        script.priority = priority;
        script.sourcePath = sourcePath;
        script.text = text;
        m_ModScripts.push_back( script );
    }

    RewardComposition RewardComposer::Compose(
        const RewardCapacityLimits& limits ) const
    {
        RewardComposition composition;

        std::vector< ModScript > scripts = m_ModScripts;
        std::sort( scripts.begin(), scripts.end(),
                   []( const ModScript& a, const ModScript& b ) {
                       if( a.priority != b.priority )
                       {
                           return a.priority > b.priority;
                       }
                       return PathUtils::ToLowerAscii( a.modFileName ) <
                              PathUtils::ToLowerAscii( b.modFileName );
                   } );

        RewardCatalog catalog;
        std::vector< RewardScript > parsed( scripts.size() );
        for( std::size_t i = 0; i < scripts.size(); ++i )
        {
            parsed[ i ].Parse( scripts[ i ].text );
            catalog.AddScript( scripts[ i ].modFileName, scripts[ i ].priority,
                               scripts[ i ].sourcePath, parsed[ i ] );
        }
        composition.catalog = catalog.Build();

        const std::string baseText = m_BaseText;
        const std::string baseSource = m_BaseSource;
        // Only a verified original base authorizes publishing. A script from
        // another mod, or one of unknown origin, is not the original. The
        // self-contained heuristic is diagnostic information, never proof.
        const bool complete = !baseText.empty() &&
                              m_BaseOrigin == RewardBaseOrigin::OriginalGame;
        composition.complete = complete;
        composition.baseSource = baseSource;
        composition.baseOrigin = m_BaseOrigin;
        if( !baseText.empty() )
        {
            if( m_BaseOrigin == RewardBaseOrigin::OriginalGame )
            {
                composition.notes.push_back( "base script provided by " + baseSource +
                                             " (OriginalGame)" );
            }
            else
            {
                composition.notes.push_back(
                    "base from '" + baseSource + "' is " +
                    BaseOriginName( m_BaseOrigin ) +
                    ", not the verified original: NOT publishable" );
            }
        }
        else
        {
            for( std::size_t i = 0; i < scripts.size(); ++i )
            {
                if( IsSelfContained( parsed[ i ] ) )
                {
                    composition.notes.push_back(
                        "script '" + scripts[ i ].modFileName + "' looks "
                        "self-contained, but that is diagnostic only: the "
                        "original script is not available" );
                    break;
                }
            }
            composition.notes.push_back(
                "no base reward script available: merged candidate is NOT publishable" );
        }

        // Index of winners by identity so base lines can be replaced.
        std::map< std::string, const RewardCatalogEntry* > winners;
        for( std::size_t i = 0; i < composition.catalog.winners.size(); ++i )
        {
            const RewardCatalogEntry& entry = composition.catalog.winners[ i ];
            winners[ RewardValidator::Identity( entry.command ) ] = &entry;
        }

        std::vector< std::string > lines;
        std::set< std::string > emitted;
        RewardScript baseScript;
        if( !baseText.empty() )
        {
            baseScript.Parse( baseText );
            const std::vector< RewardCommand >& commands = baseScript.GetCommands();
            for( std::size_t i = 0; i < commands.size(); ++i )
            {
                const RewardCommand& command = commands[ i ];
                if( command.kind == RewardCommand::Kind::BindReward &&
                    winners.find( RewardValidator::Identity( command ) ) != winners.end() )
                {
                    continue; // replaced by a mod entry
                }
                AppendLine( lines, emitted, command.raw );
            }
        }

        for( std::size_t i = 0; i < composition.catalog.winners.size(); ++i )
        {
            AppendLine( lines, emitted, composition.catalog.winners[ i ].command.raw );
        }

        // Other commands (SetCarAttributes, ...) from mod scripts that the
        // base does not already provide.
        for( std::size_t i = 0; i < scripts.size(); ++i )
        {
            const std::vector< RewardCommand >& commands = parsed[ i ].GetCommands();
            for( std::size_t j = 0; j < commands.size(); ++j )
            {
                if( commands[ j ].kind == RewardCommand::Kind::BindReward )
                {
                    continue;
                }
                AppendLine( lines, emitted, commands[ j ].raw );
            }
        }

        composition.scriptText.clear();
        for( std::size_t i = 0; i < lines.size(); ++i )
        {
            composition.scriptText += lines[ i ];
            composition.scriptText += '\n';
        }

        composition.capacity =
            RewardCapacity::Analyze( composition.catalog.winners, limits );

        bool hasError = false;
        for( std::size_t i = 0; i < composition.catalog.issues.size(); ++i )
        {
            if( composition.catalog.issues[ i ].severity == RewardIssueSeverity::Error )
            {
                hasError = true;
                break;
            }
        }
        composition.publishable = complete && !hasError &&
                                  composition.capacity.withinBudget;
        if( !composition.capacity.withinBudget )
        {
            composition.notes.push_back( "reward capacity budget exceeded" );
        }
        return composition;
    }
}
