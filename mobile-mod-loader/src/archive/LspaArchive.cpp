#include "LspaArchive.h"
#include "../util/PathUtils.h"

#include <cstring>
#include <fstream>
#include <limits>

namespace MobileModLoader
{
    namespace
    {
        const unsigned long long kDirectoryAlign = 512;
        const int kMaxDepth = 64;
        const unsigned long long kMaxEntries = 200000;

        unsigned long long AlignUp( unsigned long long value, unsigned long long alignment )
        {
            if( alignment == 0 )
            {
                return value;
            }
            const unsigned long long remainder = value % alignment;
            return remainder == 0 ? value : value + ( alignment - remainder );
        }
    }

    class LspaArchive::Impl
    {
    public:
        Impl()
            : fileSize( 0 ),
              bigEndian( false ),
              is32Bit( false ),
              alignment( 512 )
        {
        }

        bool ReadAt( unsigned long long position, void* buffer, std::size_t size,
                     std::string& error )
        {
            if( position > fileSize || size > fileSize - position )
            {
                error = "truncated archive: read past end of file";
                return false;
            }
            file.clear();
            file.seekg( static_cast< std::streamoff >( position ), std::ios::beg );
            if( !file )
            {
                error = "archive seek failed";
                return false;
            }
            file.read( static_cast< char* >( buffer ), static_cast< std::streamsize >( size ) );
            if( !file || static_cast< std::size_t >( file.gcount() ) != size )
            {
                error = "archive read failed";
                return false;
            }
            return true;
        }

        bool ReadU16( unsigned long long position, unsigned short& value, std::string& error )
        {
            unsigned char raw[ 2 ];
            if( !ReadAt( position, raw, sizeof( raw ), error ) )
            {
                return false;
            }
            value = bigEndian
                ? static_cast< unsigned short >( ( raw[ 0 ] << 8 ) | raw[ 1 ] )
                : static_cast< unsigned short >( ( raw[ 1 ] << 8 ) | raw[ 0 ] );
            return true;
        }

        bool ReadU32( unsigned long long position, unsigned int& value, std::string& error )
        {
            unsigned char raw[ 4 ];
            if( !ReadAt( position, raw, sizeof( raw ), error ) )
            {
                return false;
            }
            if( bigEndian )
            {
                value = ( static_cast< unsigned int >( raw[ 0 ] ) << 24 )
                      | ( static_cast< unsigned int >( raw[ 1 ] ) << 16 )
                      | ( static_cast< unsigned int >( raw[ 2 ] ) << 8 )
                      | static_cast< unsigned int >( raw[ 3 ] );
            }
            else
            {
                value = ( static_cast< unsigned int >( raw[ 3 ] ) << 24 )
                      | ( static_cast< unsigned int >( raw[ 2 ] ) << 16 )
                      | ( static_cast< unsigned int >( raw[ 1 ] ) << 8 )
                      | static_cast< unsigned int >( raw[ 0 ] );
            }
            return true;
        }

        bool ReadU64( unsigned long long position, unsigned long long& value,
                      std::string& error )
        {
            unsigned int low = 0;
            unsigned int high = 0;
            if( bigEndian )
            {
                if( !ReadU32( position, high, error ) || !ReadU32( position + 4, low, error ) )
                {
                    return false;
                }
            }
            else
            {
                if( !ReadU32( position, low, error ) || !ReadU32( position + 4, high, error ) )
                {
                    return false;
                }
            }
            value = ( static_cast< unsigned long long >( high ) << 32 ) | low;
            return true;
        }

        static void AppendUtf8( std::string& out, unsigned int codePoint )
        {
            if( codePoint <= 0x7F )
            {
                out += static_cast< char >( codePoint );
            }
            else if( codePoint <= 0x7FF )
            {
                out += static_cast< char >( 0xC0 | ( codePoint >> 6 ) );
                out += static_cast< char >( 0x80 | ( codePoint & 0x3F ) );
            }
            else if( codePoint <= 0xFFFF )
            {
                out += static_cast< char >( 0xE0 | ( codePoint >> 12 ) );
                out += static_cast< char >( 0x80 | ( ( codePoint >> 6 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( codePoint & 0x3F ) );
            }
            else
            {
                out += static_cast< char >( 0xF0 | ( codePoint >> 18 ) );
                out += static_cast< char >( 0x80 | ( ( codePoint >> 12 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( ( codePoint >> 6 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( codePoint & 0x3F ) );
            }
        }

        bool ReadName( unsigned long long position, std::string& name, std::string& error )
        {
            unsigned char raw[ 512 ];
            if( !ReadAt( position, raw, sizeof( raw ), error ) )
            {
                return false;
            }

            name.clear();
            for( std::size_t i = 0; i + 1 < sizeof( raw ); i += 2 )
            {
                unsigned int unit = bigEndian
                    ? ( static_cast< unsigned int >( raw[ i ] ) << 8 ) | raw[ i + 1 ]
                    : ( static_cast< unsigned int >( raw[ i + 1 ] ) << 8 ) | raw[ i ];
                if( unit == 0 )
                {
                    break;
                }

                if( unit >= 0xD800 && unit <= 0xDBFF && i + 3 < sizeof( raw ) )
                {
                    unsigned int next = bigEndian
                        ? ( static_cast< unsigned int >( raw[ i + 2 ] ) << 8 ) | raw[ i + 3 ]
                        : ( static_cast< unsigned int >( raw[ i + 3 ] ) << 8 ) | raw[ i + 2 ];
                    if( next >= 0xDC00 && next <= 0xDFFF )
                    {
                        const unsigned int codePoint =
                            0x10000 + ( ( unit - 0xD800 ) << 10 ) + ( next - 0xDC00 );
                        AppendUtf8( name, codePoint );
                        i += 2;
                        continue;
                    }
                }

                AppendUtf8( name, unit );
            }
            return true;
        }

        bool ParseEntry( unsigned long long& position, unsigned short entryType,
                         const std::string& parentPath, int depth, std::string& error )
        {
            if( depth > kMaxDepth )
            {
                error = "archive directory nesting is too deep";
                return false;
            }

            position = AlignUp( position, kDirectoryAlign );

            unsigned short flags = 0;
            if( !ReadU16( position, flags, error ) )
            {
                return false;
            }
            position += 2;

            std::string name;
            if( !ReadName( position, name, error ) )
            {
                return false;
            }
            position += 512;

            if( flags & 2 )
            {
                position += 9;
                position = AlignUp( position, 4 );
            }

            std::string path;
            if( depth == 0 )
            {
                path.clear();
            }
            else if( parentPath.empty() )
            {
                path = name;
            }
            else
            {
                path = parentPath + "/" + name;
            }

            if( entryType == 1 )
            {
                unsigned short childCount = 0;
                if( !ReadU16( position, childCount, error ) )
                {
                    return false;
                }
                position += 2;

                if( entries.size() + childCount > kMaxEntries )
                {
                    error = "archive has too many entries";
                    return false;
                }

                for( unsigned short i = 0; i < childCount; ++i )
                {
                    unsigned short childType = 0;
                    if( !ReadU16( position, childType, error ) )
                    {
                        return false;
                    }
                    position += 2;
                    if( !ParseEntry( position, childType, path, depth + 1, error ) )
                    {
                        return false;
                    }
                }
                position = AlignUp( position, kDirectoryAlign );
            }
            else if( entryType == 0 )
            {
                unsigned long long size = 0;
                unsigned long long offset = 0;
                if( is32Bit )
                {
                    unsigned int value = 0;
                    if( !ReadU32( position, value, error ) )
                    {
                        return false;
                    }
                    size = value;
                    position += 4;
                    if( !ReadU32( position, value, error ) )
                    {
                        return false;
                    }
                    offset = value;
                    position += 4;
                }
                else
                {
                    if( !ReadU64( position, size, error ) )
                    {
                        return false;
                    }
                    position += 8;
                    if( !ReadU64( position, offset, error ) )
                    {
                        return false;
                    }
                    position += 8;
                }
                position = AlignUp( position, kDirectoryAlign );

                if( offset > fileSize || size > fileSize - offset )
                {
                    error = "archive entry points outside the file: " + path;
                    return false;
                }

                Entry entry;
                entry.path = path;
                entry.size = size;
                entry.offset = offset;
                entries.push_back( entry );
            }
            else
            {
                error = "unsupported LSPA entry type";
                return false;
            }

            return true;
        }

        std::ifstream file;
        std::string path;
        unsigned long long fileSize;
        bool bigEndian;
        bool is32Bit;
        unsigned short alignment;
        std::vector< Entry > entries;
    };

    LspaArchive::LspaArchive()
        : m_Impl( new Impl() )
    {
    }

    LspaArchive::~LspaArchive()
    {
        delete m_Impl;
    }

    bool LspaArchive::Open( const std::string& filePath, std::string& error )
    {
        error.clear();
        Close();

        m_Impl->file.open( filePath.c_str(), std::ios::in | std::ios::binary );
        if( !m_Impl->file.is_open() )
        {
            error = "cannot open archive: " + filePath;
            return false;
        }
        m_Impl->path = filePath;

        m_Impl->file.seekg( 0, std::ios::end );
        const std::streamoff end = m_Impl->file.tellg();
        if( end < 0 )
        {
            error = "cannot determine archive size";
            Close();
            return false;
        }
        m_Impl->fileSize = static_cast< unsigned long long >( end );

        unsigned char header[ 16 ];
        if( !m_Impl->ReadAt( 0, header, sizeof( header ), error ) )
        {
            Close();
            return false;
        }
        if( std::memcmp( header, "LSPA", 4 ) != 0 )
        {
            error = "not an LSPA archive";
            Close();
            return false;
        }

        // Header fields are always little-endian; only the entry tree follows
        // the big-endian flag (which we read below).
        unsigned int version = 0;
        unsigned int flags = 0;
        unsigned short minor = 0;
        unsigned short align = 0;
        if( !m_Impl->ReadU32( 4, version, error ) ||
            !m_Impl->ReadU32( 8, flags, error ) ||
            !m_Impl->ReadU16( 12, minor, error ) ||
            !m_Impl->ReadU16( 14, align, error ) )
        {
            Close();
            return false;
        }
        if( version != 5 )
        {
            error = "unsupported LSPA version";
            Close();
            return false;
        }
        if( minor != 0 )
        {
            error = "unsupported LSPA minor version";
            Close();
            return false;
        }

        m_Impl->bigEndian = ( flags & 1 ) != 0;
        m_Impl->is32Bit = ( flags & 2 ) != 0;
        m_Impl->alignment = align;

        unsigned long long position = 16;
        if( !m_Impl->ParseEntry( position, 1, std::string(), 0, error ) )
        {
            Close();
            return false;
        }

        return true;
    }

    void LspaArchive::Close()
    {
        if( m_Impl->file.is_open() )
        {
            m_Impl->file.close();
        }
        m_Impl->file.clear();
        m_Impl->path.clear();
        m_Impl->fileSize = 0;
        m_Impl->entries.clear();
    }

    bool LspaArchive::IsOpen() const
    {
        return m_Impl->file.is_open();
    }

    const std::vector< LspaArchive::Entry >& LspaArchive::GetEntries() const
    {
        return m_Impl->entries;
    }

    const LspaArchive::Entry* LspaArchive::FindFile( const std::string& path ) const
    {
        const std::string wanted = PathUtils::NormalizeSeparators( path );
        for( std::size_t i = 0; i < m_Impl->entries.size(); ++i )
        {
            if( PathUtils::NormalizeSeparators( m_Impl->entries[ i ].path ) == wanted )
            {
                return &m_Impl->entries[ i ];
            }
        }
        const std::string wantedLower = PathUtils::ToLowerAscii( wanted );
        for( std::size_t i = 0; i < m_Impl->entries.size(); ++i )
        {
            if( PathUtils::ToLowerAscii(
                    PathUtils::NormalizeSeparators( m_Impl->entries[ i ].path ) ) == wantedLower )
            {
                return &m_Impl->entries[ i ];
            }
        }
        return NULL;
    }

    bool LspaArchive::ReadFile( const std::string& path,
                               std::vector< unsigned char >& data,
                               std::size_t maxSize,
                               std::string& error )
    {
        error.clear();
        data.clear();

        const Entry* entry = FindFile( path );
        if( entry == NULL )
        {
            error = "file not found in archive: " + path;
            return false;
        }
        if( entry->size > maxSize )
        {
            error = "file in archive is too large: " + path;
            return false;
        }

        data.resize( static_cast< std::size_t >( entry->size ) );
        if( data.empty() )
        {
            return true;
        }
        if( !m_Impl->ReadAt( entry->offset, &data[ 0 ], data.size(), error ) )
        {
            data.clear();
            return false;
        }
        return true;
    }

    bool LspaArchive::ReadRange( const Entry& entry,
                                 unsigned long long offset,
                                 void* buffer,
                                 std::size_t size,
                                 std::string& error )
    {
        error.clear();

        if( offset > entry.size || size > entry.size - offset )
        {
            error = "range outside archive entry: " + entry.path;
            return false;
        }
        if( size == 0 )
        {
            return true;
        }
        if( buffer == NULL )
        {
            error = "null read buffer";
            return false;
        }

        // The entry was bounds-checked against the file size at Open(), so
        // entry.offset + offset + size cannot overflow or leave the file.
        return m_Impl->ReadAt( entry.offset + offset, buffer, size, error );
    }
}
