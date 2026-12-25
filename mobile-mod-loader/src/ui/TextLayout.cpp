#include "TextLayout.h"
#include "util/Utf8.h"

#include <sstream>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            float Measure( const std::function< float( const std::string& ) >& measure,
                           const std::string& text )
            {
                if( !measure )
                {
                    return static_cast< float >( text.size() );
                }
                return measure( text );
            }

            void RemoveLastCodePoint( std::string& text )
            {
                while( !text.empty() )
                {
                    const unsigned char last =
                        static_cast< unsigned char >( text[ text.size() - 1 ] );
                    text.erase( text.size() - 1 );
                    if( ( last & 0xC0 ) != 0x80 )
                    {
                        break;
                    }
                }
            }

            // Splits a word that is wider than the available width into chunks.
            void SplitLongWord( const std::string& word, float maxWidth,
                                const std::function< float( const std::string& ) >& measure,
                                std::vector< std::string >& lines,
                                std::string& remainder )
            {
                std::string rest = word;
                while( !rest.empty() )
                {
                    std::string chunk;
                    while( !rest.empty() )
                    {
                        std::string candidate = chunk + rest[ 0 ];
                        if( !chunk.empty() && Measure( measure, candidate ) > maxWidth )
                        {
                            break;
                        }
                        chunk = candidate;
                        rest.erase( 0, 1 );
                    }
                    if( rest.empty() )
                    {
                        remainder = chunk;
                    }
                    else
                    {
                        lines.push_back( chunk );
                    }
                }
            }
        }

        std::vector< std::string > WrapText(
            const std::string& text,
            float maxWidth,
            std::size_t maxLines,
            const std::function< float( const std::string& ) >& measure )
        {
            std::vector< std::string > lines;
            if( maxLines == 0 || maxWidth <= 0.0f )
            {
                return lines;
            }

            std::istringstream stream( text );
            std::string word;
            std::string current;
            while( stream >> word )
            {
                if( current.empty() )
                {
                    if( Measure( measure, word ) <= maxWidth )
                    {
                        current = word;
                    }
                    else
                    {
                        std::string remainder;
                        SplitLongWord( word, maxWidth, measure, lines, remainder );
                        current = remainder;
                    }
                    continue;
                }

                const std::string candidate = current + " " + word;
                if( Measure( measure, candidate ) <= maxWidth )
                {
                    current = candidate;
                }
                else
                {
                    lines.push_back( current );
                    current.clear();
                    if( Measure( measure, word ) <= maxWidth )
                    {
                        current = word;
                    }
                    else
                    {
                        std::string remainder;
                        SplitLongWord( word, maxWidth, measure, lines, remainder );
                        current = remainder;
                    }
                }
            }
            if( !current.empty() )
            {
                lines.push_back( current );
            }

            if( lines.size() <= maxLines )
            {
                return lines;
            }

            lines.resize( maxLines );
            std::string& last = lines[ maxLines - 1 ];
            const std::string ellipsis( "..." );
            while( !last.empty() &&
                   Measure( measure, last + ellipsis ) > maxWidth )
            {
                RemoveLastCodePoint( last );
            }
            last += ellipsis;
            return lines;
        }

        std::string TruncateByCharacters( const std::string& text,
                                          std::size_t maxCharacters )
        {
            if( maxCharacters == 0 )
            {
                return std::string();
            }

            // Byte offset of every code point, so the cut never splits a
            // multi-byte UTF-8 sequence.
            std::vector< std::size_t > starts;
            std::size_t position = 0;
            while( position < text.size() )
            {
                starts.push_back( position );
                unsigned int codepoint = 0;
                position = DecodeUtf8( text, position, codepoint );
            }

            if( starts.size() <= maxCharacters )
            {
                return text;
            }

            const std::string ellipsis( "..." );
            if( maxCharacters <= ellipsis.size() )
            {
                return ellipsis.substr( 0, maxCharacters );
            }

            // Keep (maxCharacters - 3) code points plus the ellipsis.
            return text.substr( 0, starts[ maxCharacters - ellipsis.size() ] ) + ellipsis;
        }
    }
}
