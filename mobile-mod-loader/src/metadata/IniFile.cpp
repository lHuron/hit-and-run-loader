#include "IniFile.h"
#include "../util/PathUtils.h"

namespace MobileModLoader
{
    namespace
    {
        std::string Trim( const std::string& value )
        {
            std::size_t begin = 0;
            while( begin < value.size() &&
                   ( value[ begin ] == ' ' || value[ begin ] == '\t' ||
                     value[ begin ] == '\r' || value[ begin ] == '\n' ) )
            {
                ++begin;
            }
            std::size_t end = value.size();
            while( end > begin &&
                   ( value[ end - 1 ] == ' ' || value[ end - 1 ] == '\t' ||
                     value[ end - 1 ] == '\r' || value[ end - 1 ] == '\n' ) )
            {
                --end;
            }
            return value.substr( begin, end - begin );
        }

        bool EqualsCaseInsensitive( const std::string& a, const std::string& b )
        {
            return PathUtils::ToLowerAscii( a ) == PathUtils::ToLowerAscii( b );
        }
    }

    void IniFile::Parse( const std::string& text )
    {
        m_Entries.clear();

        std::string content( text );
        if( content.size() >= 3 &&
            static_cast< unsigned char >( content[ 0 ] ) == 0xEF &&
            static_cast< unsigned char >( content[ 1 ] ) == 0xBB &&
            static_cast< unsigned char >( content[ 2 ] ) == 0xBF )
        {
            content.erase( 0, 3 );
        }

        std::string section;
        unsigned int sectionIndex = 0;
        std::size_t lineStart = 0;
        while( lineStart <= content.size() )
        {
            std::size_t lineEnd = content.find( '\n', lineStart );
            if( lineEnd == std::string::npos )
            {
                lineEnd = content.size();
            }
            std::string line = Trim( content.substr( lineStart, lineEnd - lineStart ) );
            lineStart = lineEnd + 1;

            if( line.empty() || line[ 0 ] == ';' || line[ 0 ] == '#' )
            {
                continue;
            }

            if( line[ 0 ] == '[' )
            {
                const std::size_t close = line.find( ']' );
                if( close != std::string::npos )
                {
                    section = Trim( line.substr( 1, close - 1 ) );
                    ++sectionIndex;
                }
                continue;
            }

            const std::size_t equals = line.find( '=' );
            if( equals == std::string::npos )
            {
                continue;
            }

            Entry entry;
            entry.section = section;
            entry.sectionIndex = sectionIndex;
            entry.key = Trim( line.substr( 0, equals ) );
            entry.value = Trim( line.substr( equals + 1 ) );
            if( !entry.key.empty() )
            {
                m_Entries.push_back( entry );
            }
        }
    }

    bool IniFile::HasSection( const std::string& section ) const
    {
        for( std::size_t i = 0; i < m_Entries.size(); ++i )
        {
            if( EqualsCaseInsensitive( m_Entries[ i ].section, section ) )
            {
                return true;
            }
        }
        return false;
    }

    std::string IniFile::GetValue( const std::string& section, const std::string& key ) const
    {
        for( std::size_t i = 0; i < m_Entries.size(); ++i )
        {
            if( EqualsCaseInsensitive( m_Entries[ i ].section, section ) &&
                EqualsCaseInsensitive( m_Entries[ i ].key, key ) )
            {
                return m_Entries[ i ].value;
            }
        }
        return std::string();
    }

    std::vector< std::string > IniFile::GetValues( const std::string& section,
                                                  const std::string& key ) const
    {
        std::vector< std::string > values;
        for( std::size_t i = 0; i < m_Entries.size(); ++i )
        {
            if( EqualsCaseInsensitive( m_Entries[ i ].section, section ) &&
                EqualsCaseInsensitive( m_Entries[ i ].key, key ) )
            {
                values.push_back( m_Entries[ i ].value );
            }
        }
        return values;
    }

    const std::vector< IniFile::Entry >& IniFile::GetEntries() const
    {
        return m_Entries;
    }
}
