#include "RewardCatalog.h"

#include "util/PathUtils.h"

#include <algorithm>
#include <cstdio>
#include <map>

namespace MobileModLoader
{
    namespace
    {
        bool EntryOrder( const RewardCatalogEntry& a, const RewardCatalogEntry& b )
        {
            if( a.priority != b.priority )
            {
                return a.priority > b.priority;
            }
            const std::string left = PathUtils::ToLowerAscii( a.sourceMod );
            const std::string right = PathUtils::ToLowerAscii( b.sourceMod );
            if( left != right )
            {
                return left < right;
            }
            if( a.sourcePath != b.sourcePath )
            {
                return a.sourcePath < b.sourcePath;
            }
            return a.command.lineNumber < b.command.lineNumber;
        }

        bool IsDefaultQuest( const RewardCommand& command )
        {
            return command.questType == "defaultskin" ||
                   command.questType == "defaultcar";
        }

        bool OutputOrder( const RewardCatalogEntry& a, const RewardCatalogEntry& b )
        {
            if( a.command.level != b.command.level )
            {
                return a.command.level < b.command.level;
            }
            // BindReward executes in script order and later default bindings
            // overwrite earlier ones. Put lower-priority default entries first
            // so the highest-priority mod wins at runtime even when two mods
            // use different reward names for the same default quest.
            if( IsDefaultQuest( a.command ) && IsDefaultQuest( b.command ) &&
                a.command.questType == b.command.questType &&
                a.priority != b.priority )
            {
                return a.priority < b.priority;
            }
            if( a.command.rewardType != b.command.rewardType )
            {
                return a.command.rewardType < b.command.rewardType;
            }
            if( a.command.seller != b.command.seller )
            {
                return a.command.seller < b.command.seller;
            }
            const std::string left = PathUtils::ToLowerAscii( a.command.name );
            const std::string right = PathUtils::ToLowerAscii( b.command.name );
            if( left != right )
            {
                return left < right;
            }
            return EntryOrder( a, b );
        }

        void AddIssue( std::vector< RewardIssue >& issues,
                       RewardIssueSeverity severity,
                       const char* code,
                       const std::string& message,
                       const RewardCatalogEntry& entry )
        {
            RewardIssue issue;
            issue.severity = severity;
            issue.code = code;
            issue.message = message;
            issue.sourceMod = entry.sourceMod;
            issue.rewardName = entry.command.name;
            issue.level = entry.command.level;
            issues.push_back( issue );
        }
    }

    RewardCatalogStats::RewardCatalogStats()
        : detected( 0 ), valid( 0 ), duplicates( 0 ), incompatible( 0 ),
          rejected( 0 ), publishable( 0 )
    {
    }

    RewardCatalogResult::RewardCatalogResult()
    {
    }

    void RewardCatalog::Clear()
    {
        m_Entries.clear();
        m_ScriptIssues.clear();
    }

    void RewardCatalog::AddScript( const std::string& modFileName,
                                   int priority,
                                   const std::string& sourcePath,
                                   const RewardScript& script )
    {
        const std::vector< std::string >& warnings = script.GetWarnings();
        for( std::size_t i = 0; i < warnings.size(); ++i )
        {
            RewardIssue issue;
            issue.severity = RewardIssueSeverity::Warning;
            issue.code = "script-warning";
            issue.message = warnings[ i ];
            issue.sourceMod = modFileName;
            m_ScriptIssues.push_back( issue );
        }

        const std::vector< RewardCommand >& commands = script.GetCommands();
        for( std::size_t i = 0; i < commands.size(); ++i )
        {
            if( commands[ i ].kind != RewardCommand::Kind::BindReward )
            {
                continue;
            }
            RewardCatalogEntry entry;
            entry.command = commands[ i ];
            entry.sourceMod = modFileName;
            entry.priority = priority;
            entry.sourcePath = sourcePath;
            m_Entries.push_back( entry );
        }
    }

    const std::vector< RewardCatalogEntry >& RewardCatalog::GetEntries() const
    {
        return m_Entries;
    }

    RewardCatalogResult RewardCatalog::Build() const
    {
        RewardCatalogResult result;
        result.issues = m_ScriptIssues;

        // Per-entry validation.
        std::vector< RewardCatalogEntry > valid;
        for( std::size_t i = 0; i < m_Entries.size(); ++i )
        {
            const RewardCatalogEntry& entry = m_Entries[ i ];
            ++result.stats.detected;
            const bool ok = RewardValidator::ValidateEntry(
                entry.command, entry.sourceMod, result.issues );
            if( !ok )
            {
                result.rejectedEntries.push_back( entry );
                ++result.stats.rejected;
                continue;
            }
            valid.push_back( entry );
        }
        result.stats.valid = static_cast< unsigned int >( valid.size() );

        // Merge by identity.
        std::map< std::string, std::vector< RewardCatalogEntry > > groups;
        for( std::size_t i = 0; i < valid.size(); ++i )
        {
            groups[ RewardValidator::Identity( valid[ i ].command ) ].push_back( valid[ i ] );
        }

        std::vector< RewardCatalogEntry > merged;
        for( std::map< std::string, std::vector< RewardCatalogEntry > >::iterator it =
                 groups.begin(); it != groups.end(); ++it )
        {
            std::vector< RewardCatalogEntry >& group = it->second;
            std::sort( group.begin(), group.end(), EntryOrder );
            const RewardCatalogEntry& winner = group[ 0 ];
            merged.push_back( winner );
            const std::string winnerPayload = RewardValidator::Payload( winner.command );
            for( std::size_t i = 1; i < group.size(); ++i )
            {
                if( RewardValidator::Payload( group[ i ].command ) == winnerPayload )
                {
                    result.duplicates.push_back( group[ i ] );
                    ++result.stats.duplicates;
                    AddIssue( result.issues, RewardIssueSeverity::Warning,
                              "reward-duplicate",
                              "duplicate reward; higher priority kept",
                              group[ i ] );
                }
                else
                {
                    result.incompatibleEntries.push_back( group[ i ] );
                    ++result.stats.incompatible;
                    AddIssue( result.issues, RewardIssueSeverity::Warning,
                              "reward-conflict",
                              "reward with the same identity but different data; "
                              "higher priority kept",
                              group[ i ] );
                }
            }
        }

        // Model prefix collisions: CharacterManager truncates names to six
        // characters, so two different rewards would load the same model.
        std::sort( merged.begin(), merged.end(), EntryOrder );
        std::map< std::string, RewardCatalogEntry > models;
        std::vector< RewardCatalogEntry > winners;
        for( std::size_t i = 0; i < merged.size(); ++i )
        {
            const RewardCatalogEntry& entry = merged[ i ];
            char level[ 16 ];
            std::snprintf( level, sizeof( level ), "%d", entry.command.level );
            const std::string key = std::string( level ) + "|" +
                RewardValidator::ModelKey( entry.command );
            std::map< std::string, RewardCatalogEntry >::iterator existing =
                models.find( key );
            if( existing == models.end() )
            {
                models[ key ] = entry;
                winners.push_back( entry );
                continue;
            }
            if( PathUtils::ToLowerAscii( existing->second.command.fileName ) ==
                PathUtils::ToLowerAscii( entry.command.fileName ) )
            {
                // Same model, different display names: safe but worth noting.
                winners.push_back( entry );
                AddIssue( result.issues, RewardIssueSeverity::Warning,
                          "model-shared", "two rewards share the same six-character "
                          "model prefix and model file", entry );
                continue;
            }
            result.incompatibleEntries.push_back( entry );
            ++result.stats.incompatible;
            AddIssue( result.issues, RewardIssueSeverity::Error,
                      "model-prefix-collision",
                      "six-character model prefix collides with a different model: " +
                      existing->second.command.name, entry );
        }

        std::sort( winners.begin(), winners.end(), OutputOrder );
        result.winners = winners;
        result.stats.publishable = static_cast< unsigned int >( winners.size() );
        return result;
    }
}
