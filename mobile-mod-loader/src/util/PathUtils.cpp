#include "PathUtils.h"

#include <vector>

namespace MobileModLoader
{
    namespace PathUtils
    {
        std::string ToLowerAscii( const std::string& value )
        {
            std::string result( value );
            for( std::size_t i = 0; i < result.size(); ++i )
            {
                char c = result[ i ];
                if( c >= 'A' && c <= 'Z' )
                {
                    result[ i ] = static_cast< char >( c - 'A' + 'a' );
                }
            }
            return result;
        }

        std::string NormalizeSeparators( const std::string& value )
        {
            std::string result( value );
            for( std::size_t i = 0; i < result.size(); ++i )
            {
                if( result[ i ] == '\\' )
                {
                    result[ i ] = '/';
                }
            }
            return result;
        }

        std::string Join( const std::string& directory, const std::string& name )
        {
            if( directory.empty() )
            {
                return name;
            }
            std::string result( directory );
            if( result[ result.size() - 1 ] != '/' && result[ result.size() - 1 ] != '\\' )
            {
                result += '/';
            }
            result += name;
            return result;
        }

        std::string FileName( const std::string& path )
        {
            std::size_t pos = path.find_last_of( "/\\" );
            if( pos == std::string::npos )
            {
                return path;
            }
            return path.substr( pos + 1 );
        }

        std::string Stem( const std::string& path )
        {
            std::string name = FileName( path );
            std::size_t pos = name.find_last_of( '.' );
            if( pos == std::string::npos || pos == 0 )
            {
                return name;
            }
            return name.substr( 0, pos );
        }

        std::string Extension( const std::string& path )
        {
            std::string name = FileName( path );
            std::size_t pos = name.find_last_of( '.' );
            if( pos == std::string::npos )
            {
                return std::string();
            }
            return ToLowerAscii( name.substr( pos ) );
        }

        bool EndsWithCaseInsensitive( const std::string& value, const std::string& suffix )
        {
            if( suffix.size() > value.size() )
            {
                return false;
            }
            const std::string tail = ToLowerAscii( value.substr( value.size() - suffix.size() ) );
            return tail == ToLowerAscii( suffix );
        }

        bool StartsWithCaseInsensitive( const std::string& value, const std::string& prefix )
        {
            if( prefix.size() > value.size() )
            {
                return false;
            }
            return ToLowerAscii( value.substr( 0, prefix.size() ) ) == ToLowerAscii( prefix );
        }

        bool NormalizeVirtualPath( const std::string& value, std::string& normalized )
        {
            normalized.clear();
            const std::string path = NormalizeSeparators( value );
            std::string component;
            std::vector< std::string > parts;
            for( std::size_t i = 0; i <= path.size(); ++i )
            {
                if( i == path.size() || path[ i ] == '/' )
                {
                    if( component == ".." )
                    {
                        return false;
                    }
                    if( !component.empty() && component != "." )
                    {
                        parts.push_back( component );
                    }
                    component.clear();
                }
                else
                {
                    component += path[ i ];
                }
            }
            for( std::size_t i = 0; i < parts.size(); ++i )
            {
                if( i > 0 )
                {
                    normalized += '/';
                }
                normalized += parts[ i ];
            }
            return !normalized.empty();
        }
    }
}
