#ifndef MOBILE_MOD_LOADER_PATH_UTILS_H
#define MOBILE_MOD_LOADER_PATH_UTILS_H

#include <string>

namespace MobileModLoader
{
    namespace PathUtils
    {
        // ASCII-only case folding. Paths inside LSPA/RCF archives are compared
        // case-insensitively by the engine, so we use the same rule.
        std::string ToLowerAscii( const std::string& value );

        // Converts '\' to '/'.
        std::string NormalizeSeparators( const std::string& value );

        std::string Join( const std::string& directory, const std::string& name );

        // Last component of a path ("a/b/c.lmlm" -> "c.lmlm").
        std::string FileName( const std::string& path );

        // File name without its last extension ("c.lmlm" -> "c").
        std::string Stem( const std::string& path );

        // Extension including the dot, lowercased (".LMLM" -> ".lmlm").
        std::string Extension( const std::string& path );

        bool EndsWithCaseInsensitive( const std::string& value, const std::string& suffix );

        bool StartsWithCaseInsensitive( const std::string& value, const std::string& prefix );

        // Normalizes an archive-relative path: '/' separators, no leading
        // './' or '/', no empty components. Returns false for paths that try
        // to escape with "..".
        bool NormalizeVirtualPath( const std::string& value, std::string& normalized );
    }
}

#endif // MOBILE_MOD_LOADER_PATH_UTILS_H
