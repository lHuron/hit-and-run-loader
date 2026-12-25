#include "RewardValidator.h"

#include "util/PathUtils.h"

#include <cctype>
#include <cstdio>

namespace MobileModLoader
{
    namespace
    {
        void AddIssue( std::vector< RewardIssue >& issues,
                       RewardIssueSeverity severity,
                       const char* code,
                       const std::string& message,
                       const RewardCommand& command,
                       const std::string& sourceMod )
        {
            RewardIssue issue;
            issue.severity = severity;
            issue.code = code;
            issue.message = message;
            issue.sourceMod = sourceMod;
            issue.rewardName = command.name;
            issue.level = command.level;
            issues.push_back( issue );
        }

        bool IsKnownRewardType( const std::string& type )
        {
            return type == "skin" || type == "car" || type == "fe_toy";
        }

        bool IsKnownQuestType( const std::string& quest )
        {
            return quest == "forsale" || quest == "streetrace" ||
                   quest == "bonusmission" || quest == "cards" ||
                   quest == "goldcards" || quest == "defaultcar" ||
                   quest == "defaultskin" ||
                   // CustomRewardQuestSupport extended quest types.
                   quest == "wasps" || quest == "busted" ||
                   quest == "doorbell" || quest == "evaded" ||
                   quest == "getin" || quest == "hitandrun" ||
                   quest == "maxcoins";
        }

        bool IsKnownSeller( const std::string& seller )
        {
            return seller == "interior" || seller == "simpson" || seller == "gil";
        }

        bool HasUnsafeFileComponent( const std::string& fileName )
        {
            std::string normalized = fileName;
            for( std::size_t i = 0; i < normalized.size(); ++i )
            {
                if( normalized[ i ] == '/' )
                {
                    normalized[ i ] = '\\';
                }
            }
            if( normalized.empty() )
            {
                return false;
            }
            if( normalized[ 0 ] == '\\' )
            {
                return true; // absolute
            }
            if( normalized.size() >= 2 && normalized[ 1 ] == ':' )
            {
                return true; // drive-prefixed
            }
            std::size_t start = 0;
            while( start <= normalized.size() )
            {
                const std::size_t end = normalized.find( '\\', start );
                const std::string part = normalized.substr(
                    start, end == std::string::npos ? std::string::npos : end - start );
                if( part == ".." )
                {
                    return true;
                }
                if( end == std::string::npos )
                {
                    break;
                }
                start = end + 1;
            }
            return false;
        }

        // Reward names become part of art\chars\<name>_m.p3d, of text IDs and
        // of a six-character model key. Only ASCII letters, digits, '_' and
        // '-' are accepted: anything else can produce invalid identifiers or
        // a truncated multibyte sequence (CharacterManager cuts at 6 bytes).
        bool HasUnsafeNameCharacter( const std::string& name )
        {
            for( std::size_t i = 0; i < name.size(); ++i )
            {
                const unsigned char c = static_cast< unsigned char >( name[ i ] );
                const bool allowed =
                    ( c >= 'A' && c <= 'Z' ) ||
                    ( c >= 'a' && c <= 'z' ) ||
                    ( c >= '0' && c <= '9' ) ||
                    c == '_' || c == '-';
                if( !allowed )
                {
                    return true;
                }
            }
            return false;
        }
    }

    bool RewardValidator::ValidateEntry( const RewardCommand& command,
                                         const std::string& sourceMod,
                                         std::vector< RewardIssue >& issues )
    {
        const std::size_t before = issues.size();
        if( command.kind != RewardCommand::Kind::BindReward )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "not-bind-reward",
                      "command is not BindReward", command, sourceMod );
            return false;
        }

        if( command.name.empty() )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "empty-name",
                      "reward name is empty", command, sourceMod );
        }
        else if( command.name.size() > 15 )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "name-too-long",
                      "reward name exceeds 15 characters", command, sourceMod );
        }
        else if( HasUnsafeNameCharacter( command.name ) )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "invalid-name",
                      "reward name may only contain A-Z, a-z, 0-9, '_' and '-'",
                      command, sourceMod );
        }

        if( command.fileName.empty() )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "empty-file",
                      "reward file is empty", command, sourceMod );
        }
        else if( command.fileName.size() > 63 )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "file-too-long",
                      "reward file exceeds 63 characters", command, sourceMod );
        }
        else if( HasUnsafeFileComponent( command.fileName ) )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "unsafe-file",
                      "reward file is absolute or contains '..'", command, sourceMod );
        }

        if( command.level < 1 || command.level > 7 )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "invalid-level",
                      "reward level must be 1..7", command, sourceMod );
        }

        if( !IsKnownRewardType( command.rewardType ) )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "unknown-type",
                      "unknown reward type: " + command.rewardType,
                      command, sourceMod );
        }

        if( !IsKnownQuestType( command.questType ) )
        {
            AddIssue( issues, RewardIssueSeverity::Error, "unknown-quest",
                      "unknown quest type: " + command.questType,
                      command, sourceMod );
        }

        if( command.questType == "forsale" )
        {
            if( command.cost < 0 )
            {
                AddIssue( issues, RewardIssueSeverity::Error, "invalid-cost",
                          "forsale reward has no valid cost", command, sourceMod );
            }
            if( !IsKnownSeller( command.seller ) )
            {
                AddIssue( issues, RewardIssueSeverity::Error, "invalid-seller",
                          "forsale reward has no valid seller", command, sourceMod );
            }
        }

        for( std::size_t i = before; i < issues.size(); ++i )
        {
            if( issues[ i ].severity == RewardIssueSeverity::Error )
            {
                return false;
            }
        }
        return true;
    }

    std::string RewardValidator::ModelKey( const RewardCommand& command )
    {
        return PathUtils::ToLowerAscii( command.name ).substr( 0, 6 );
    }

    std::string RewardValidator::Identity( const RewardCommand& command )
    {
        char level[ 16 ];
        std::snprintf( level, sizeof( level ), "%d", command.level );
        const std::string lowerName = PathUtils::ToLowerAscii( command.name );
        if( command.questType == "forsale" )
        {
            return std::string( "merch|" ) + level + "|" + lowerName;
        }
        return std::string( "reward|" ) + level + "|" +
               PathUtils::ToLowerAscii( command.questType ) + "|" + lowerName;
    }

    std::string RewardValidator::Payload( const RewardCommand& command )
    {
        char extra[ 32 ];
        std::snprintf( extra, sizeof( extra ), "|%d", command.cost );
        return PathUtils::ToLowerAscii( command.fileName ) + "|" +
               PathUtils::ToLowerAscii( command.rewardType ) + extra + "|" +
               PathUtils::ToLowerAscii( command.seller );
    }
}
