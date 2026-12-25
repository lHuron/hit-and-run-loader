#ifndef MOBILE_MOD_LOADER_LSPA_ARCHIVE_H
#define MOBILE_MOD_LOADER_LSPA_ARCHIVE_H

#include <cstddef>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Read-only reader for LSPA v5 archives (.lmlm mod containers).
    //
    // The parser is defensive: every offset/length is bounds-checked against
    // the real file size, directory depth and entry count are limited, and a
    // malformed archive is rejected with an error message instead of crashing.
    class LspaArchive
    {
    public:
        struct Entry
        {
            std::string path;      // '/'-separated, as stored in the archive
            unsigned long long size;
            unsigned long long offset;
        };

        LspaArchive();
        ~LspaArchive();

        bool Open( const std::string& filePath, std::string& error );
        void Close();
        bool IsOpen() const;

        const std::vector< Entry >& GetEntries() const;

        // Case-insensitive path lookup ('/' and '\' are treated alike).
        const Entry* FindFile( const std::string& path ) const;

        // Reads one entry into memory, rejecting entries larger than maxSize.
        bool ReadFile( const std::string& path,
                       std::vector< unsigned char >& data,
                       std::size_t maxSize,
                       std::string& error );

        // Reads [offset, offset + size) of one entry directly into `buffer`,
        // without allocating. The range must lie inside the entry; callers
        // that share an archive must serialize their calls (ArchiveReader
        // does so with its mutex).
        bool ReadRange( const Entry& entry,
                        unsigned long long offset,
                        void* buffer,
                        std::size_t size,
                        std::string& error );

    private:
        LspaArchive( const LspaArchive& ) = delete;
        LspaArchive& operator=( const LspaArchive& ) = delete;

        class Impl;
        Impl* m_Impl;
    };
}

#endif // MOBILE_MOD_LOADER_LSPA_ARCHIVE_H
