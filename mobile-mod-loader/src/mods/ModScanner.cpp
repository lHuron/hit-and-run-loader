#include "ModScanner.h"
#include "../util/PathUtils.h"

#include <algorithm>
#include <cstring>

#if defined( _WIN32 )
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

namespace MobileModLoader
{
    namespace
    {
        bool ComparePaths( const std::string& a, const std::string& b )
        {
            return PathUtils::ToLowerAscii( a ) < PathUtils::ToLowerAscii( b );
        }
    }

    bool ModScanner::DirectoryExists( const std::string& directory )
    {
#if defined( _WIN32 )
        const DWORD attributes = GetFileAttributesA( directory.c_str() );
        return attributes != INVALID_FILE_ATTRIBUTES &&
               ( attributes & FILE_ATTRIBUTE_DIRECTORY ) != 0;
#else
        struct stat info;
        return stat( directory.c_str(), &info ) == 0 && S_ISDIR( info.st_mode );
#endif
    }

    bool ModScanner::FindLmlmFiles( const std::string& directory,
                                    std::vector< std::string >& files,
                                    std::string& error )
    {
        files.clear();
        error.clear();

        if( !DirectoryExists( directory ) )
        {
            error = "mods directory not found: " + directory;
            return false;
        }

#if defined( _WIN32 )
        const std::string pattern = PathUtils::Join( directory, "*" );
        WIN32_FIND_DATAA data;
        HANDLE handle = FindFirstFileA( pattern.c_str(), &data );
        if( handle == INVALID_HANDLE_VALUE )
        {
            error = "cannot list mods directory: " + directory;
            return false;
        }
        do
        {
            if( ( data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ) != 0 )
            {
                continue;
            }
            const std::string name( data.cFileName );
            if( PathUtils::Extension( name ) == ".lmlm" )
            {
                files.push_back( PathUtils::Join( directory, name ) );
            }
        } while( FindNextFileA( handle, &data ) != 0 );
        FindClose( handle );
#else
        DIR* dir = opendir( directory.c_str() );
        if( dir == NULL )
        {
            error = "cannot list mods directory: " + directory;
            return false;
        }

        struct dirent* item = NULL;
        while( ( item = readdir( dir ) ) != NULL )
        {
            const std::string name( item->d_name );
            if( name == "." || name == ".." )
            {
                continue;
            }
            const std::string fullPath = PathUtils::Join( directory, name );
            struct stat info;
            if( stat( fullPath.c_str(), &info ) != 0 || !S_ISREG( info.st_mode ) )
            {
                continue;
            }
            if( PathUtils::Extension( name ) == ".lmlm" )
            {
                files.push_back( fullPath );
            }
        }
        closedir( dir );
#endif

        std::sort( files.begin(), files.end(), ComparePaths );
        return true;
    }
}
