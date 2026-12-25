#ifndef MOBILE_MOD_LOADER_MOD_SCANNER_H
#define MOBILE_MOD_LOADER_MOD_SCANNER_H

#include <string>
#include <vector>

namespace MobileModLoader
{
    // Filesystem discovery for mod archives. Kept separate from ModManager so
    // the directory-listing logic is the only platform-specific part.
    class ModScanner
    {
    public:
        static bool DirectoryExists( const std::string& directory );

        // Returns every regular file with a .lmlm extension (case-insensitive),
        // sorted deterministically by path. Returns false only when the
        // directory cannot be read.
        static bool FindLmlmFiles( const std::string& directory,
                                   std::vector< std::string >& files,
                                   std::string& error );
    };
}

#endif // MOBILE_MOD_LOADER_MOD_SCANNER_H
