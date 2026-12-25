#include "RewardScript.h"

#include <cctype>
#include <cstdlib>
#include <sstream>

namespace MobileModLoader
{
    namespace
    {
        std::string Trim( const std::string& value )
        {
            std::size_t begin = 0;
            while( begin < value.size() &&
                   std::isspace( static_cast< unsigned char >( value[ begin ] ) ) )
            {
                ++begin;
            }
            std::size_t end = value.size();
            while( end > begin &&
                   std::isspace( static_cast< unsigned char >( value[ end - 1 ] ) ) )
            {
                --end;
            }
            return value.substr( begin, end - begin );
        }

        // Removes a // comment that is outside of double quotes. Escaped
        // quotes (\" or \\) inside a string do not change the quote state.
        std::string StripComment( const std::string& line )
        {
            bool inQuotes = false;
            for( std::size_t i = 0; i + 1 < line.size(); ++i )
            {
                const char c = line[ i ];
                if( inQuotes && c == '\\' &&
                    ( line[ i + 1 ] == '"' || line[ i + 1 ] == '\\' ) )
                {
                    ++i; // skip the escaped character
                }
                else if( c == '"' )
                {
                    inQuotes = !inQuotes;
                }
                else if( !inQuotes && c == '/' && line[ i + 1 ] == '/' )
                {
                    return line.substr( 0, i );
                }
            }
            return line;
        }

        std::vector< std::string > SplitArguments( const std::string& inside )
        {
            std::vector< std::string > arguments;
            std::string current;
            bool inQuotes = false;
            for( std::size_t i = 0; i < inside.size(); ++i )
            {
                const char c = inside[ i ];
                if( c == '"' )
                {
                    inQuotes = !inQuotes;
                    current += c;
                }
                else if( c == '\\' && inQuotes && i + 1 < inside.size() &&
                         inside[ i + 1 ] == '"' )
                {
                    current += c;
                    current += inside[ ++i ];
                }
                else if( c == ',' && !inQuotes )
                {
                    arguments.push_back( Trim( current ) );
                    current.clear();
                }
                else
                {
                    current += c;
                }
            }
            if( !Trim( current ).empty() || !arguments.empty() )
            {
                arguments.push_back( Trim( current ) );
            }
            return arguments;
        }

        std::string Unquote( const std::string& value )
        {
            if( value.size() >= 2 && value[ 0 ] == '"' && value[ value.size() - 1 ] == '"' )
            {
                return value.substr( 1, value.size() - 2 );
            }
            return value;
        }

        bool ParseInt( const std::string& value, int& out )
        {
            const std::string trimmed = Trim( value );
            if( trimmed.empty() )
            {
                return false;
            }
            char* end = NULL;
            const long parsed = std::strtol( trimmed.c_str(), &end, 10 );
            if( end == NULL || *end != '\0' )
            {
                return false;
            }
            out = static_cast< int >( parsed );
            return true;
        }

        std::string CommandName( const std::string& line )
        {
            std::size_t end = 0;
            while( end < line.size() &&
                   ( std::isalpha( static_cast< unsigned char >( line[ end ] ) ) ||
                     line[ end ] == '_' ) )
            {
                ++end;
            }
            return line.substr( 0, end );
        }
    }

    RewardCommand::RewardCommand()
        : kind( Kind::Other ),
          level( 0 ),
          cost( 0 ),
          lineNumber( 0 )
    {
    }

    void RewardScript::Clear()
    {
        m_Commands.clear();
        m_Warnings.clear();
    }

    void RewardScript::Parse( const std::string& text )
    {
        // Parsing is stateless from the caller's point of view: reusing an
        // instance must not keep commands or warnings from a previous script.
        Clear();

        std::istringstream stream( text );
        std::string line;
        std::size_t lineNumber = 0;
        while( std::getline( stream, line ) )
        {
            ++lineNumber;
            if( !line.empty() && line[ line.size() - 1 ] == '\r' )
            {
                line.erase( line.size() - 1 );
            }
            const std::string trimmed = Trim( StripComment( line ) );
            if( trimmed.empty() )
            {
                continue;
            }

            RewardCommand command;
            command.raw = trimmed;
            command.lineNumber = lineNumber;
            const std::string name = CommandName( trimmed );

            const std::size_t open = trimmed.find( '(' );
            const std::size_t close = trimmed.rfind( ')' );
            if( open == std::string::npos || close == std::string::npos || close < open )
            {
                command.kind = RewardCommand::Kind::Other;
                m_Commands.push_back( command );
                continue;
            }

            const std::vector< std::string > rawArguments =
                SplitArguments( trimmed.substr( open + 1, close - open - 1 ) );
            std::vector< std::string > arguments;
            for( std::size_t i = 0; i < rawArguments.size(); ++i )
            {
                arguments.push_back( Unquote( rawArguments[ i ] ) );
            }

            if( name == "BindReward" )
            {
                if( arguments.size() < 5 )
                {
                    m_Warnings.push_back(
                        "line " + std::to_string( lineNumber ) +
                        ": BindReward with too few arguments; kept as opaque" );
                    command.kind = RewardCommand::Kind::Other;
                    m_Commands.push_back( command );
                    continue;
                }
                command.kind = RewardCommand::Kind::BindReward;
                command.name = arguments[ 0 ];
                command.fileName = arguments[ 1 ];
                command.rewardType = arguments[ 2 ];
                command.questType = arguments[ 3 ];
                if( !ParseInt( arguments[ 4 ], command.level ) )
                {
                    m_Warnings.push_back(
                        "line " + std::to_string( lineNumber ) +
                        ": invalid BindReward level" );
                    command.level = 0;
                }
                if( command.questType == "forsale" )
                {
                    if( arguments.size() < 7 ||
                        !ParseInt( arguments[ 5 ], command.cost ) )
                    {
                        m_Warnings.push_back(
                            "line " + std::to_string( lineNumber ) +
                            ": forsale BindReward without cost/seller" );
                        command.cost = -1;
                    }
                    else
                    {
                        command.seller = arguments[ 6 ];
                    }
                }
                m_Commands.push_back( command );
            }
            else if( name == "SetCarAttributes" )
            {
                command.kind = RewardCommand::Kind::SetCarAttributes;
                if( !arguments.empty() )
                {
                    command.carName = arguments[ 0 ];
                }
                m_Commands.push_back( command );
            }
            else
            {
                command.kind = RewardCommand::Kind::Other;
                m_Commands.push_back( command );
            }
        }
    }

    const std::vector< RewardCommand >& RewardScript::GetCommands() const
    {
        return m_Commands;
    }

    const std::vector< std::string >& RewardScript::GetWarnings() const
    {
        return m_Warnings;
    }

    bool RewardScript::IsEmpty() const
    {
        return m_Commands.empty();
    }
}
