// Unit tests for the Mobile Mod Loader mod detection, metadata reading and
// UI layout/pointer model. They do not need the game, RAD or Android:
// synthetic LSPA archives and INI files are generated in a temporary
// directory.
//
// Build/run (from the port root):
//   g++ -std=c++11 -Wall -Wextra -Werror
//       -I mobile-mod-loader/include -I mobile-mod-loader/src
//       -I mobile-mod-loader/third_party/lua-5.3.5/src
//       $(find mobile-mod-loader/src -name '*.cpp'
//           ! -path '*/lua/*' ! -name 'BitmapFont.cpp'
//           ! -name 'ModLoaderUi.cpp' ! -name 'UiRenderer.cpp')
//       mobile-mod-loader/src/lua/LuaRuntime.cpp
//       mobile-mod-loader/src/lua/LuaState.cpp
//       mobile-mod-loader/src/lua/LuaAPI.cpp
//       mobile-mod-loader/src/lua/LuaBridge.cpp
//       mobile-mod-loader/src/lua/LuaRedirect.cpp
//       mobile-mod-loader/src/lua/LuaFileSystem.cpp
//       mobile-mod-loader/src/lua/LuaModContext.cpp
//       mobile-mod-loader/tests/test_mod_loader.cpp
//       <libmml-lua.a> -pthread -llog
// (or configure CMake with -DMOBILE_MOD_LOADER_BUILD_TESTS=ON)
//
// The Lua runtime and the API bridge have their own tests:
// tests/test_lua_runtime.cpp.

#include "MobileModLoader.h"
#include "Localization.h"
#include "ModHackIds.h"
#include "FrameMath.h"

#include "archive/LspaArchive.h"
#include "compat/CapabilityRegistry.h"
#include "compat/CompatibilityEngine.h"
#include "compat/HackRegistry.h"
#include "compat/JointCompatibility.h"
#include "compat/JointCompatibilityController.h"
#include "hacks/HackSettings.h"
#include "metadata/IniFile.h"
#include "metadata/MetaIni.h"
#include "mods/ModScanner.h"
#include "mods/ModContent.h"
#include "rad/RadSource.h"
#include "rewards/RewardCapacity.h"
#include "rewards/RewardCatalog.h"
#include "rewards/RewardComposer.h"
#include "rewards/RewardScript.h"
#include "rewards/StableRewardId.h"
#include "rewards/RewardSaveStore.h"
#include "rewards/RewardValidator.h"
#include "saves/CustomSaveDataStore.h"
#include "settings/ModConfiguration.h"
#include "settings/ModSettings.h"
#include "ui/CompatibilityViewModel.h"
#include "ui/HackListModel.h"
#include "ui/ModListModel.h"
#include "ui/PointerController.h"
#include "ui/TextLayout.h"
#include "ui/UiModel.h"
#include "lua/LuaBridge.h"
#include "lua/LuaFileSystem.h"
#include "lua/LuaModContext.h"
#include "lua/LuaRedirect.h"
#include "lua/LuaState.h"
#include "util/PathUtils.h"
#include "util/Sha256.h"
#include "util/Utf8.h"
#include "vfs/BaseGameFiles.h"
#include "vfs/ModContentRegistry.h"
#include "vfs/VfsSnapshot.h"
#include "vfs/VirtualFileSystem.h"

#include <atomic>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>

#if defined( _WIN32 )
#include <direct.h>
#include <sys/utime.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>
#endif

namespace
{
    int gChecks = 0;
    int gFailures = 0;

    void Check( bool condition, const char* expression, int line )
    {
        ++gChecks;
        if( !condition )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s\n", line, expression );
        }
    }

    void CheckEqual( const std::string& actual, const std::string& expected,
                     const char* expression, int line )
    {
        ++gChecks;
        if( actual != expected )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s (expected '%s', got '%s')\n",
                         line, expression, expected.c_str(), actual.c_str() );
        }
    }

    template < typename T >
    void CheckEqual( const T& actual, const T& expected,
                     const char* expression, int line )
    {
        ++gChecks;
        if( !( actual == expected ) )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s (values differ)\n", line, expression );
        }
    }

#define CHECK( expr ) Check( ( expr ), #expr, __LINE__ )
#define CHECK_EQ( actual, expected ) CheckEqual( ( actual ), ( expected ), #actual, __LINE__ )

    std::string TempBase()
    {
        const char* tmp = std::getenv( "TMPDIR" );
        if( tmp != NULL && tmp[ 0 ] != '\0' )
        {
            return tmp;
        }
#if defined( _WIN32 )
        char buffer[ MAX_PATH ];
        DWORD length = GetTempPathA( MAX_PATH, buffer );
        return length > 0 ? std::string( buffer ) : std::string( "." );
#else
        return "/tmp";
#endif
    }

    std::string MakeTempDir()
    {
        std::string base = TempBase();
        if( !base.empty() && base[ base.size() - 1 ] == '/' )
        {
            base.erase( base.size() - 1 );
        }

#if defined( _WIN32 )
        const std::string path = base + "\\mml-test";
        _mkdir( path.c_str() );
        return path;
#else
        std::string pattern = base + "/mml-test-XXXXXX";
        std::vector< char > buffer( pattern.begin(), pattern.end() );
        buffer.push_back( '\0' );
        char* result = mkdtemp( &buffer[ 0 ] );
        return result != NULL ? std::string( result ) : std::string();
#endif
    }

    void RemoveTree( const std::string& path )
    {
#if defined( _WIN32 )
        std::string command = "rmdir /s /q \"" + path + "\"";
        std::system( command.c_str() );
#else
        struct stat info;
        if( stat( path.c_str(), &info ) != 0 )
        {
            return;
        }
        if( S_ISDIR( info.st_mode ) )
        {
            DIR* dir = opendir( path.c_str() );
            if( dir != NULL )
            {
                struct dirent* item = NULL;
                while( ( item = readdir( dir ) ) != NULL )
                {
                    const std::string name( item->d_name );
                    if( name == "." || name == ".." )
                    {
                        continue;
                    }
                    RemoveTree( path + "/" + name );
                }
                closedir( dir );
            }
            rmdir( path.c_str() );
        }
        else
        {
            unlink( path.c_str() );
        }
#endif
    }

    bool MakeDirs( const std::string& root, const std::string& relative )
    {
        std::string current = root;
        std::size_t position = 0;
        while( position < relative.size() )
        {
            const std::size_t slash = relative.find( '/', position );
            const std::string part = slash == std::string::npos
                ? relative.substr( position )
                : relative.substr( position, slash - position );
            if( !part.empty() && part != "." )
            {
                current += "/" + part;
#if defined( _WIN32 )
                if( _mkdir( current.c_str() ) != 0 && errno != EEXIST )
#else
                if( mkdir( current.c_str(), 0700 ) != 0 && errno != EEXIST )
#endif
                {
                    return false;
                }
            }
            if( slash == std::string::npos )
            {
                break;
            }
            position = slash + 1;
        }
        return true;
    }

    bool WriteFile( const std::string& path, const std::string& content )
    {
        std::ofstream out( path.c_str(), std::ios::out | std::ios::binary );
        if( !out.is_open() )
        {
            return false;
        }
        out.write( content.data(), static_cast< std::streamsize >( content.size() ) );
        return out.good();
    }

    bool FileExists( const std::string& path )
    {
        std::ifstream in( path.c_str(), std::ios::in | std::ios::binary );
        return in.good();
    }

    bool PatchAt( const std::string& path, std::streamoff position,
                  const unsigned char* data, std::size_t size )
    {
        std::fstream file( path.c_str(), std::ios::in | std::ios::out | std::ios::binary );
        if( !file.is_open() )
        {
            return false;
        }
        file.seekp( position );
        file.write( reinterpret_cast< const char* >( data ),
                    static_cast< std::streamsize >( size ) );
        return file.good();
    }

    // ---- synthetic LSPA v5 writer ----------------------------------------
    struct ArchiveFile
    {
        std::string name;
        std::string content;
    };

    class LspaWriter
    {
    public:
        explicit LspaWriter( bool bigEndian = false, bool is32Bit = false )
            : m_BigEndian( bigEndian ), m_Is32Bit( is32Bit )
        {
        }

        bool Write( const std::string& path, const std::vector< ArchiveFile >& files )
        {
            m_Data.clear();
            AppendBytes( "LSPA", 4 );
            // The LSPA header itself is always little-endian; the flags field
            // declares the endianness used by the entry tree.
            const bool savedEndian = m_BigEndian;
            m_BigEndian = false;
            AppendU32( 5 );
            AppendU32( ( savedEndian ? 1u : 0u ) | ( m_Is32Bit ? 2u : 0u ) );
            AppendU16( 0 );
            AppendU16( 512 );
            m_BigEndian = savedEndian;
            PadTo( 512 );

            // Root directory entry.
            AppendU16( 0 );
            AppendName( "" );
            AppendU16( static_cast< unsigned short >( files.size() ) );

            std::vector< std::size_t > sizePositions;
            std::vector< std::size_t > offsetPositions;
            for( std::size_t i = 0; i < files.size(); ++i )
            {
                AppendU16( 0 ); // file entry type, immediately before the 512 boundary
                PadTo( 512 );
                AppendU16( 0 ); // flags
                AppendName( files[ i ].name );
                sizePositions.push_back( m_Data.size() );
                if( m_Is32Bit ) { AppendU32( 0 ); } else { AppendU64( 0 ); }
                offsetPositions.push_back( m_Data.size() );
                if( m_Is32Bit ) { AppendU32( 0 ); } else { AppendU64( 0 ); }
                PadTo( 512 );
            }
            PadTo( 512 );

            for( std::size_t i = 0; i < files.size(); ++i )
            {
                const std::size_t offset = m_Data.size();
                AppendBytes( files[ i ].content.data(), files[ i ].content.size() );
                PadTo( 512 );
                if( m_Is32Bit )
                {
                    PatchU32( sizePositions[ i ],
                              static_cast< unsigned int >( files[ i ].content.size() ) );
                    PatchU32( offsetPositions[ i ], static_cast< unsigned int >( offset ) );
                }
                else
                {
                    PatchU64( sizePositions[ i ],
                              static_cast< unsigned long long >( files[ i ].content.size() ) );
                    PatchU64( offsetPositions[ i ],
                              static_cast< unsigned long long >( offset ) );
                }
            }

            std::ofstream out( path.c_str(), std::ios::out | std::ios::binary );
            if( !out.is_open() )
            {
                return false;
            }
            out.write( reinterpret_cast< const char* >( &m_Data[ 0 ] ),
                       static_cast< std::streamsize >( m_Data.size() ) );
            return out.good();
        }

    private:
        void AppendU16( unsigned short value )
        {
            unsigned char raw[ 2 ];
            if( m_BigEndian )
            {
                raw[ 0 ] = static_cast< unsigned char >( value >> 8 );
                raw[ 1 ] = static_cast< unsigned char >( value );
            }
            else
            {
                raw[ 0 ] = static_cast< unsigned char >( value );
                raw[ 1 ] = static_cast< unsigned char >( value >> 8 );
            }
            m_Data.insert( m_Data.end(), raw, raw + 2 );
        }

        void AppendU32( unsigned int value )
        {
            unsigned char raw[ 4 ];
            for( int i = 0; i < 4; ++i )
            {
                const int shift = m_BigEndian ? ( 3 - i ) * 8 : i * 8;
                raw[ i ] = static_cast< unsigned char >( value >> shift );
            }
            m_Data.insert( m_Data.end(), raw, raw + 4 );
        }

        void AppendU64( unsigned long long value )
        {
            if( m_BigEndian )
            {
                AppendU32( static_cast< unsigned int >( value >> 32 ) );
                AppendU32( static_cast< unsigned int >( value ) );
            }
            else
            {
                AppendU32( static_cast< unsigned int >( value ) );
                AppendU32( static_cast< unsigned int >( value >> 32 ) );
            }
        }

        void AppendName( const std::string& name )
        {
            for( std::size_t i = 0; i < 512; i += 2 )
            {
                unsigned short unit = 0;
                if( i / 2 < name.size() )
                {
                    unit = static_cast< unsigned char >( name[ i / 2 ] );
                }
                AppendU16( unit );
            }
        }

        void AppendBytes( const void* data, std::size_t size )
        {
            const unsigned char* bytes = static_cast< const unsigned char* >( data );
            m_Data.insert( m_Data.end(), bytes, bytes + size );
        }

        void PadTo( std::size_t alignment )
        {
            while( m_Data.size() % alignment != 0 )
            {
                m_Data.push_back( 0 );
            }
        }

        void PatchU32( std::size_t position, unsigned int value )
        {
            for( int i = 0; i < 4; ++i )
            {
                const int shift = m_BigEndian ? ( 3 - i ) * 8 : i * 8;
                m_Data[ position + i ] = static_cast< unsigned char >( value >> shift );
            }
        }

        void PatchU64( std::size_t position, unsigned long long value )
        {
            if( m_BigEndian )
            {
                PatchU32( position, static_cast< unsigned int >( value >> 32 ) );
                PatchU32( position + 4, static_cast< unsigned int >( value ) );
            }
            else
            {
                PatchU32( position, static_cast< unsigned int >( value ) );
                PatchU32( position + 4, static_cast< unsigned int >( value >> 32 ) );
            }
        }

        bool m_BigEndian;
        bool m_Is32Bit;
        std::vector< unsigned char > m_Data;
    };

    // ---- synthetic cement library (.rcf) writer --------------------------
    class RcfWriter
    {
    public:
        void Add( const std::string& name, const std::string& content )
        {
            File file;
            file.name = name;
            file.content = content;
            m_Files.push_back( file );
        }

        bool Write( const std::string& path ) const
        {
            struct Entry
            {
                unsigned int hash;
                unsigned int offset;
                std::string content;
            };
            std::vector< Entry > entries;
            for( std::size_t i = 0; i < m_Files.size(); ++i )
            {
                Entry entry;
                entry.hash = RadHash( m_Files[ i ].name );
                entry.offset = 0;
                entry.content = m_Files[ i ].content;
                entries.push_back( entry );
            }
            std::sort( entries.begin(), entries.end(),
                       []( const Entry& a, const Entry& b ) {
                           return a.hash < b.hash;
                       } );

            const unsigned int headerStart = 512;
            const unsigned int entriesStart = headerStart + 16u;
            const unsigned int entriesEnd =
                entriesStart +
                static_cast< unsigned int >( entries.size() ) * 12u;
            const unsigned int dataStart = ( entriesEnd + 511u ) & ~511u;
            std::vector< unsigned char > data( dataStart, 0 );

            std::memcpy( &data[ 0 ], "RADCORE CEMENT LIBRARY", 22 );
            data[ 32 ] = 1; // version major
            data[ 33 ] = 2; // version minor
            data[ 34 ] = 0; // little endian
            data[ 35 ] = 1; // valid
            PutLe32( data, 44, headerStart );
            PutLe32( data, headerStart,
                     static_cast< unsigned int >( entries.size() ) );
            PutLe32( data, headerStart + 4, 0 );
            PutLe32( data, headerStart + 8, dataStart );

            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                entries[ i ].offset =
                    static_cast< unsigned int >( data.size() );
                data.insert( data.end(), entries[ i ].content.begin(),
                             entries[ i ].content.end() );
                const unsigned int pos =
                    entriesStart +
                    static_cast< unsigned int >( i ) * 12u;
                PutLe32( data, pos, entries[ i ].hash );
                PutLe32( data, pos + 4, entries[ i ].offset );
                PutLe32( data, pos + 8,
                         static_cast< unsigned int >(
                             entries[ i ].content.size() ) );
            }

            std::ofstream out( path.c_str(),
                               std::ios::out | std::ios::binary );
            if( !out.is_open() )
            {
                return false;
            }
            out.write( reinterpret_cast< const char* >( &data[ 0 ] ),
                       static_cast< std::streamsize >( data.size() ) );
            return out.good();
        }

    private:
        struct File
        {
            std::string name;
            std::string content;
        };

        // Same radMakeCaseInsensitiveKey32 hash used by radcore cement libs.
        static unsigned int RadHash( const std::string& value )
        {
            unsigned int key = 0;
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                const unsigned char raw =
                    static_cast< unsigned char >( value[ i ] );
                const unsigned int c = raw < 'a'
                    ? static_cast< unsigned int >( raw + 'a' - 'A' )
                    : static_cast< unsigned int >( raw );
                key = ( key << 5 ) - key + c;
            }
            return key;
        }

        static void PutLe32( std::vector< unsigned char >& data,
                             std::size_t position, unsigned int value )
        {
            data[ position ] = static_cast< unsigned char >( value );
            data[ position + 1 ] = static_cast< unsigned char >( value >> 8 );
            data[ position + 2 ] = static_cast< unsigned char >( value >> 16 );
            data[ position + 3 ] = static_cast< unsigned char >( value >> 24 );
        }

        std::vector< File > m_Files;
    };

    // ---- tests -----------------------------------------------------------
    void TestPathUtils()
    {
        CHECK_EQ( MobileModLoader::PathUtils::ToLowerAscii( "AbC.LMLM" ), "abc.lmlm" );
        CHECK_EQ( MobileModLoader::PathUtils::NormalizeSeparators( "a\\b\\c" ), "a/b/c" );
        CHECK_EQ( MobileModLoader::PathUtils::FileName( "a/b/c.lmlm" ), "c.lmlm" );
        CHECK_EQ( MobileModLoader::PathUtils::Stem( "a/b/c.lmlm" ), "c" );
        CHECK_EQ( MobileModLoader::PathUtils::Extension( "a/b/C.LMLM" ), ".lmlm" );
        CHECK( MobileModLoader::PathUtils::EndsWithCaseInsensitive( "Mod.LMLM", ".lmlm" ) );
    }

    void TestIniFile()
    {
        const std::string text =
            "\xEF\xBB\xBF; comment\n"
            "[Miscellaneous]\n"
            "InternalName = MyMod\n"
            "Version=1.2.3\n"
            "version = 9.9.9\n"
            "\n"
            "[Author]\n"
            "Name = Alice\n"
            "Name = Bob\n"
            "malformed line\n";

        MobileModLoader::IniFile ini;
        ini.Parse( text );
        CHECK_EQ( ini.GetValue( "miscellaneous", "internalname" ), "MyMod" );
        CHECK_EQ( ini.GetValue( "Miscellaneous", "version" ), "1.2.3" );
        CHECK_EQ( ini.GetValues( "Author", "Name" ).size(), static_cast< std::size_t >( 2 ) );
        CHECK( ini.HasSection( "AUTHOR" ) );
        CHECK( ini.GetValue( "Missing", "Name" ).empty() );
    }

    void TestLspaArchive()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const std::string path = dir + "/sample.lmlm";
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nName=Sample\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/test.txt", "hello" } );
        LspaWriter writer;
        CHECK( writer.Write( path, files ) );

        MobileModLoader::LspaArchive archive;
        std::string error;
        CHECK( archive.Open( path, error ) );
        CHECK( archive.IsOpen() );
        CHECK_EQ( static_cast< unsigned int >( archive.GetEntries().size() ), 2u );
        CHECK( archive.FindFile( "meta.INI" ) != NULL );

        std::vector< unsigned char > data;
        CHECK( archive.ReadFile( "Meta.ini", data, 1024, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ), "[Miscellaneous]\nName=Sample\n" );

        CHECK( !archive.ReadFile( "missing.bin", data, 1024, error ) );
        CHECK( !error.empty() );

        // Bad magic.
        CHECK( WriteFile( dir + "/bad.lmlm", "NOPE1234" ) );
        MobileModLoader::LspaArchive bad;
        CHECK( !bad.Open( dir + "/bad.lmlm", error ) );

        // Truncated archive: valid header, no directory.
        std::string truncated( "LSPA", 4 );
        truncated.append( 12, '\0' );
        CHECK( WriteFile( dir + "/truncated.lmlm", truncated ) );
        MobileModLoader::LspaArchive truncatedArchive;
        CHECK( !truncatedArchive.Open( dir + "/truncated.lmlm", error ) );

        // Big-endian, 32-bit archive.
        std::vector< ArchiveFile > oneFile;
        oneFile.push_back( ArchiveFile{ "Meta.ini", "be" } );
        LspaWriter bigEndianWriter( true, true );
        CHECK( bigEndianWriter.Write( dir + "/be.lmlm", oneFile ) );
        MobileModLoader::LspaArchive bigEndianArchive;
        CHECK( bigEndianArchive.Open( dir + "/be.lmlm", error ) );
        CHECK_EQ( static_cast< unsigned int >( bigEndianArchive.GetEntries().size() ), 1u );
        CHECK( bigEndianArchive.ReadFile( "meta.INI", data, 1024, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ), "be" );

        // Corrupt a 32-bit little-endian file offset so it points past EOF.
        // Layout for one file: root at 512, child type at 1028, file entry at
        // 1536, size at 2050, offset at 2054 (see LspaWriter).
        LspaWriter corruptWriter( false, true );
        CHECK( corruptWriter.Write( dir + "/corrupt.lmlm", oneFile ) );
        const unsigned char badOffset[ 4 ] = { 0xFF, 0xFF, 0xFF, 0x7F };
        CHECK( PatchAt( dir + "/corrupt.lmlm", 2054, badOffset, 4 ) );
        MobileModLoader::LspaArchive corruptArchive;
        CHECK( !corruptArchive.Open( dir + "/corrupt.lmlm", error ) );
        CHECK( !error.empty() );

        RemoveTree( dir );
    }

    void TestModManager()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "InternalName=FullMod\n"
            "Name=Full Mod\n"
            "Version=2.0\n"
            "Description=A complete mod\n"
            "[Author]\n"
            "Name=Alice\n"
            "Name=Bob\n" } );
        CHECK( writer.Write( dir + "/full.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nInternalName=IncompleteMod\n" } );
        CHECK( writer.Write( dir + "/incomplete.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nName=Upper\n" } );
        CHECK( writer.Write( dir + "/UPPER.LMLM", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "CustomFiles/file.txt", "no metadata" } );
        CHECK( writer.Write( dir + "/no_meta.lmlm", files ) );

        CHECK( WriteFile( dir + "/bad_magic.lmlm", "this is not an LSPA archive" ) );
        CHECK( WriteFile( dir + "/ignored.txt", "not a mod" ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        CHECK_EQ( manager.GetModsDirectory(), dir );
        CHECK( manager.Refresh() );
        CHECK_EQ( static_cast< unsigned int >( manager.GetModCount() ), 3u );
        CHECK_EQ( static_cast< unsigned int >( manager.GetInvalidModCount() ), 2u );

        bool foundFull = false;
        bool foundIncomplete = false;
        bool foundUpper = false;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            const MobileModLoader::ModInfo& info = manager.GetMods()[ i ];
            CHECK( info.valid );
            CHECK( info.error.empty() );
            if( info.fileName == "full.lmlm" )
            {
                foundFull = true;
                CHECK_EQ( info.metadata.name, "Full Mod" );
                CHECK_EQ( info.metadata.author, "Alice, Bob" );
                CHECK_EQ( info.metadata.version, "2.0" );
                CHECK_EQ( info.metadata.description, "A complete mod" );
                CHECK_EQ( info.metadata.internalName, "FullMod" );
            }
            if( info.fileName == "incomplete.lmlm" )
            {
                foundIncomplete = true;
                CHECK_EQ( info.metadata.name, "IncompleteMod" );
                CHECK( info.metadata.author.empty() );
                CHECK( info.metadata.version.empty() );
                CHECK( info.metadata.description.empty() );
            }
            if( info.fileName == "UPPER.LMLM" )
            {
                foundUpper = true;
            }
        }
        CHECK( foundFull );
        CHECK( foundIncomplete );
        CHECK( foundUpper );

        bool foundNoMeta = false;
        bool foundBadMagic = false;
        for( std::size_t i = 0; i < manager.GetInvalidMods().size(); ++i )
        {
            const MobileModLoader::ModInfo& info = manager.GetInvalidMods()[ i ];
            CHECK( !info.valid );
            CHECK( !info.error.empty() );
            if( info.fileName == "no_meta.lmlm" )
            {
                foundNoMeta = true;
                CHECK_EQ( info.error, "Meta.ini not found" );
            }
            if( info.fileName == "bad_magic.lmlm" )
            {
                foundBadMagic = true;
            }
        }
        CHECK( foundNoMeta );
        CHECK( foundBadMagic );

        // Persisted enabled state: valid mods only.
        const std::string settingsPath = dir + "/ModLoader.ini";
        CHECK( manager.LoadModSettings( settingsPath ) );
        CHECK( manager.HasModSettingsStorage() );
        CHECK( manager.SetModEnabled( "full.lmlm", true ) );
        CHECK( manager.IsModEnabled( "full.lmlm" ) );
        CHECK( !manager.SetModEnabled( "bad_magic.lmlm", true ) );
        CHECK( manager.Refresh() );
        CHECK( manager.IsModEnabled( "full.lmlm" ) );

        // Missing directory is a controlled error, not a crash.
        manager.SetModsDirectory( dir + "/does-not-exist" );
        CHECK( !manager.Refresh() );
        CHECK( !manager.GetLastError().empty() );
        CHECK_EQ( static_cast< unsigned int >( manager.GetModCount() ), 0u );
        CHECK_EQ( static_cast< unsigned int >( manager.GetInvalidModCount() ), 0u );

        RemoveTree( dir );
    }

    void TestUiModelAtResolution( float width, float height )
    {
        MobileModLoader::Ui::Model model;
        model.SetViewport( width, height );
        const MobileModLoader::Ui::Layout& layout = model.GetLayout();

        CHECK( layout.sidebar.width > 0.0f );
        CHECK( layout.sidebar.height >= height - 0.01f );
        CHECK( layout.playButton.Right() <= width + 0.01f );
        CHECK( layout.playButton.height >= 44.0f );
        CHECK( layout.content.x >= layout.sidebar.Right() - 0.01f );
        CHECK( layout.content.Right() <= width + 0.01f );
        CHECK( layout.content.Bottom() <= height + 0.01f );
        CHECK( layout.listArea.height > 0.0f );
        CHECK( layout.sectionItems[ 0 ].Right() <= layout.sidebar.Right() + 0.01f );

        const float playX = layout.playButton.x + layout.playButton.width * 0.5f;
        const float playY = layout.playButton.y + layout.playButton.height * 0.5f;
        CHECK( model.HitTest( playX, playY ).action == MobileModLoader::Ui::Action::Play );

        for( int i = 0; i < 4; ++i )
        {
            const MobileModLoader::Ui::Rect item = layout.sectionItems[ i ];
            const MobileModLoader::Ui::Hit hit = model.HitTest(
                item.x + item.width * 0.5f, item.y + item.height * 0.5f );
            CHECK( hit.action == MobileModLoader::Ui::Action::OpenSection );
            CHECK( hit.index == i );
        }

        // The settings panel always fits on screen.
        model.OpenSettings( 0, 3 );
        CHECK( model.GetLayout().settingsPanel.x >= 0.0f );
        CHECK( model.GetLayout().settingsPanel.Right() <= width + 0.01f );
        CHECK( model.GetLayout().settingsPanel.Bottom() <= height + 0.01f );
        CHECK( model.GetLayout().settingsRowCount == 3u );
        CHECK( model.GetLayout().settingsClose.Bottom() <= height + 0.01f );
        model.CloseSettings();
    }

    void TestUiModel()
    {
        TestUiModelAtResolution( 1280.0f, 720.0f );
        TestUiModelAtResolution( 720.0f, 1280.0f );
        TestUiModelAtResolution( 1920.0f, 1080.0f );
        TestUiModelAtResolution( 480.0f, 800.0f );
        TestUiModelAtResolution( 2560.0f, 1440.0f );

        MobileModLoader::Ui::Model model;
        model.SetViewport( 1280.0f, 720.0f );
        CHECK( model.GetSection() == MobileModLoader::Ui::Section::Mods );
        model.SetSection( MobileModLoader::Ui::Section::Hacks );
        CHECK( model.GetSection() == MobileModLoader::Ui::Section::Hacks );
        CHECK( model.HitTest( model.GetLayout().refreshButton.x + 2.0f,
                              model.GetLayout().refreshButton.y + 2.0f ).action !=
               MobileModLoader::Ui::Action::Refresh );

        model.SetSection( MobileModLoader::Ui::Section::Mods );
        CHECK( model.HitTest( model.GetLayout().refreshButton.x + 2.0f,
                              model.GetLayout().refreshButton.y + 2.0f ).action ==
               MobileModLoader::Ui::Action::Refresh );

        model.SetItemCount( 20 );
        CHECK( model.GetMaxScroll() > 0.0f );
        model.ScrollBy( 100000.0f );
        CHECK( model.GetScrollOffset() == model.GetMaxScroll() );
        model.ScrollBy( -100000.0f );
        CHECK( model.GetScrollOffset() == 0.0f );

        const MobileModLoader::Ui::Layout& layout = model.GetLayout();
        const MobileModLoader::Ui::Hit chipHit = model.HitTest(
            layout.filterChips[ 1 ].x + 2.0f, layout.filterChips[ 1 ].y + 2.0f );
        CHECK( chipHit.action == MobileModLoader::Ui::Action::Filter );
        CHECK( chipHit.index == 1 );
        CHECK( model.HitTest( layout.sortButton.x + 2.0f,
                              layout.sortButton.y + 2.0f ).action ==
               MobileModLoader::Ui::Action::Sort );

        const MobileModLoader::Ui::Rect switchRect = model.GetItemSwitchRect( 0 );
        const MobileModLoader::Ui::Hit switchHit = model.HitTest(
            switchRect.x + switchRect.width * 0.5f,
            switchRect.y + switchRect.height * 0.5f );
        CHECK( switchHit.action == MobileModLoader::Ui::Action::ToggleMod );
        CHECK( switchHit.index == 0 );

        // Gear sits left of the switch and opens the settings panel.
        const MobileModLoader::Ui::Rect gearRect = model.GetItemGearRect( 0 );
        CHECK( gearRect.Right() <= switchRect.x );
        const MobileModLoader::Ui::Hit gearHit = model.HitTest(
            gearRect.x + gearRect.width * 0.5f,
            gearRect.y + gearRect.height * 0.5f );
        CHECK( gearHit.action == MobileModLoader::Ui::Action::OpenSettings );
        CHECK( gearHit.index == 0 );

        // While open the panel is modal: the controls behind it do not react.
        model.OpenSettings( 0, 8 );
        CHECK( model.IsSettingsOpen() );
        CHECK( model.GetSettingsModIndex() == 0 );
        CHECK( model.HitTest( layout.refreshButton.x + 2.0f,
                              layout.refreshButton.y + 2.0f ).action ==
               MobileModLoader::Ui::Action::None );
        CHECK( model.HitTest( layout.settingsClose.x + 2.0f,
                              layout.settingsClose.y + 2.0f ).action ==
               MobileModLoader::Ui::Action::CloseSettings );
        CHECK( model.GetLayout().settingsRowCount > 0 );
        const MobileModLoader::Ui::Hit rowHit = model.HitTest(
            layout.settingsRows[ 0 ].x + 2.0f, layout.settingsRows[ 0 ].y + 2.0f );
        CHECK( rowHit.action == MobileModLoader::Ui::Action::SettingRow );
        CHECK( rowHit.index == 0 );

        // Many rows are paged.
        model.OpenSettings( 0, 100 );
        CHECK( model.GetSettingsPageCount() > 1 );
        CHECK( model.HitTest( layout.settingsPageDown.x + 2.0f,
                              layout.settingsPageDown.y + 2.0f ).action ==
               MobileModLoader::Ui::Action::SettingsPageDown );
        model.SetSettingsPage( 1 );
        CHECK( model.GetSettingsPage() == 1u );
        CHECK( model.GetSettingsRowAt( 0 ) ==
               static_cast< int >( model.GetLayout().settingsRowCount ) );
        model.SetSettingsPage( 1000 );
        CHECK( model.GetSettingsPage() == model.GetSettingsPageCount() - 1 );
        model.CloseSettings();
        CHECK( !model.IsSettingsOpen() );

        // Hacks cards expose the same gear button left of the switch; the
        // action index points at the hack row (locked gear taps are ignored
        // by the UI when the row has no options).
        model.SetSection( MobileModLoader::Ui::Section::Hacks );
        const MobileModLoader::Ui::Rect hackSwitchRect =
            model.GetItemSwitchRect( 0 );
        const MobileModLoader::Ui::Rect hackGearRect =
            model.GetItemGearRect( 0 );
        CHECK( hackGearRect.Right() <= hackSwitchRect.x );
        const MobileModLoader::Ui::Hit hackGearHit = model.HitTest(
            hackGearRect.x + hackGearRect.width * 0.5f,
            hackGearRect.y + hackGearRect.height * 0.5f );
        CHECK( hackGearHit.action ==
               MobileModLoader::Ui::Action::OpenHackSettings );
        CHECK( hackGearHit.index == 0 );
        const MobileModLoader::Ui::Hit hackSwitchHit = model.HitTest(
            hackSwitchRect.x + hackSwitchRect.width * 0.5f,
            hackSwitchRect.y + hackSwitchRect.height * 0.5f );
        CHECK( hackSwitchHit.action ==
               MobileModLoader::Ui::Action::ToggleHack );
        CHECK( hackSwitchHit.index == 0 );
        model.SetSection( MobileModLoader::Ui::Section::Mods );

        // Sidebar expanded -> compact -> expanded, with animated width and
        // content reflow (no overlap, content grows when compact).
        const MobileModLoader::Ui::Rect expandedContent = model.GetLayout().content;
        const float expandedWidth = model.GetSidebarWidth();
        CHECK( !model.IsSidebarCompact() );
        CHECK( !model.IsSidebarAnimating() );
        model.SetSidebarCompact( true );
        CHECK( model.IsSidebarCompact() );
        CHECK( model.IsSidebarAnimating() );
        model.Update( 0.05f );
        CHECK( model.GetSidebarTransition() > 0.0f &&
               model.GetSidebarTransition() < 1.0f );
        CHECK( model.GetSidebarWidth() < expandedWidth );
        model.Update( 5.0f );
        CHECK( !model.IsSidebarAnimating() );
        CHECK( model.GetSidebarTransition() == 1.0f );
        const MobileModLoader::Ui::Rect compactContent = model.GetLayout().content;
        CHECK( model.GetSidebarWidth() < expandedWidth );
        CHECK( compactContent.x < expandedContent.x );
        CHECK( compactContent.width > expandedContent.width );
        CHECK( compactContent.x >= model.GetLayout().sidebar.Right() - 0.01f );
        CHECK( compactContent.Right() <= model.GetWidth() + 0.01f );
        // Icons stay inside the compact sidebar.
        for( int i = 0; i < 4; ++i )
        {
            const MobileModLoader::Ui::Rect icon = model.GetLayout().sectionIcons[ i ];
            CHECK( icon.x >= 0.0f );
            CHECK( icon.Right() <= model.GetLayout().sidebar.Right() + 0.01f );
        }
        // Interim frame during the animation also keeps content clear of the
        // sidebar.
        model.SetSidebarCompact( false );
        model.Update( 0.08f );
        CHECK( model.GetLayout().content.x >= model.GetLayout().sidebar.Right() - 0.01f );
        CHECK( model.GetLayout().content.Right() <= model.GetWidth() + 0.01f );
        model.Update( 5.0f );
        CHECK( !model.IsSidebarAnimating() );
        CHECK( model.GetSidebarTransition() == 0.0f );
        CHECK( model.GetSidebarWidth() == expandedWidth );

        // Settings screen: compact-sidebar and dependency-button switches.
        model.SetSection( MobileModLoader::Ui::Section::Settings );
        const MobileModLoader::Ui::Layout& settingsLayout = model.GetLayout();
        CHECK( settingsLayout.settingsCard.x >= settingsLayout.content.x );
        CHECK( settingsLayout.settingsCard.Right() <=
               settingsLayout.content.Right() + 0.01f );
        CHECK( settingsLayout.compactToggle.x +
                   settingsLayout.compactToggle.width <=
               settingsLayout.settingsCard.Right() + 0.01f );
        const MobileModLoader::Ui::Hit compactHit = model.HitTest(
            settingsLayout.compactToggle.x + 4.0f,
            settingsLayout.compactToggle.y + 4.0f );
        CHECK( compactHit.action == MobileModLoader::Ui::Action::ToggleCompactSidebar );
        CHECK( settingsLayout.modDependencyToggle.x +
                   settingsLayout.modDependencyToggle.width <=
               settingsLayout.settingsCard.Right() + 0.01f );
        CHECK( settingsLayout.modDependencyRow.y >
               settingsLayout.compactRow.y );
        const MobileModLoader::Ui::Hit dependencyHit = model.HitTest(
            settingsLayout.modDependencyToggle.x + 4.0f,
            settingsLayout.modDependencyToggle.y + 4.0f );
        CHECK( dependencyHit.action ==
               MobileModLoader::Ui::Action::ToggleModDependencyButton );
        CHECK( settingsLayout.languageRow.y >
               settingsLayout.modDependencyRow.y );
        CHECK( settingsLayout.languageChoice.x +
                   settingsLayout.languageChoice.width <=
               settingsLayout.settingsCard.Right() + 0.01f );
        CHECK( settingsLayout.languageRow.Bottom() <=
               settingsLayout.settingsCard.Bottom() + 0.01f );
        const MobileModLoader::Ui::Hit languageHit = model.HitTest(
            settingsLayout.languageChoice.x +
                settingsLayout.languageChoice.width * 0.5f,
            settingsLayout.languageChoice.y +
                settingsLayout.languageChoice.height * 0.5f );
        CHECK( languageHit.action ==
               MobileModLoader::Ui::Action::CycleLanguage );
        CHECK( !model.IsModDependencyButtonVisible() );
        model.SetModDependencyButtonVisible( true );
        CHECK( model.IsModDependencyButtonVisible() );
        model.SetModDependencyButtonVisible( false );

        // About screen: licenses row expands/collapses.
        model.SetSection( MobileModLoader::Ui::Section::About );
        const MobileModLoader::Ui::Rect licButton =
            model.GetLayout().aboutLicensesButton;
        CHECK( model.HitTest( licButton.x + 4.0f, licButton.y + 4.0f ).action ==
               MobileModLoader::Ui::Action::AboutLicenses );
        const float collapsedHeight = model.GetLayout().aboutCard.height;
        model.SetAboutLicensesExpanded( true );
        CHECK( model.IsAboutLicensesExpanded() );
        CHECK( model.GetLayout().aboutCard.height > collapsedHeight );
        model.SetAboutLicensesExpanded( false );
        model.SetSection( MobileModLoader::Ui::Section::Mods );

        // Resizing keeps the chosen compact target.
        model.SetSidebarCompact( true, true );
        CHECK( model.IsSidebarCompact() );
        model.SetViewport( 1920.0f, 1080.0f );
        CHECK( model.IsSidebarCompact() );
        CHECK( model.GetSidebarTransition() == 1.0f );
        CHECK( model.GetLayout().content.x >=
               model.GetLayout().sidebar.Right() - 0.01f );

        model.ScrollBy( 50.0f );
        model.SetItemCount( 0 );
        CHECK( model.GetScrollOffset() == 0.0f );
    }

    void TestHackListModel()
    {
        using MobileModLoader::CapabilityStatus;
        using MobileModLoader::ModInfo;
        using MobileModLoader::ModSettings;
        using MobileModLoader::Ui::Action;
        using MobileModLoader::Ui::HackListModel;
        using MobileModLoader::Ui::HackRow;
        using MobileModLoader::Ui::Hit;
        using MobileModLoader::Ui::Model;
        using MobileModLoader::Ui::Rect;
        using MobileModLoader::Ui::Section;

        ModInfo enabled;
        enabled.fileName = "fcm.lmlm";
        enabled.metadata.name = "FCM Full Game Plus";
        enabled.valid = true;
        enabled.enabled = true;
        enabled.capabilities.requiredHacks.push_back( "CustomFiles" );
        enabled.capabilities.requiredHacks.push_back( "CustomText" );
        enabled.capabilities.requiredHacks.push_back( "CustomLimits" );

        ModInfo disabled;
        disabled.fileName = "off.lmlm";
        disabled.metadata.name = "Disabled Mod";
        disabled.valid = true;
        disabled.enabled = false;
        disabled.capabilities.requiredHacks.push_back( "HackSupport" );

        std::vector< ModInfo > mods;
        mods.push_back( enabled );
        mods.push_back( disabled );

        HackListModel model;
        model.SetSource( MobileModLoader::HackRegistry::GetInstance(), mods );
        const std::vector< HackRow >& rows = model.GetRows();
        CHECK( !rows.empty() );
        CHECK_EQ( rows.size(), static_cast< std::size_t >( 47 ) );

        // Only the requested built-in hacks are visible, in category and
        // category-internal order. Mod-feature and internal entries are hidden.
        static const char* const expectedIds[] = {
            "nocheats", "nojumplimit", "notimelimits",
            "unlockallmissions", "unlockalloutfits", "unlockallvehicles",
            "unlockbonusgame",
            "cancellableinitialwalk", "noaudio", "orbitcamera",
            "invertcameracontrols", "freecamera",
            "drunkcamera", "noautomaticsavedgameload",
            "nosavedgames", "perlevelcoincount", "replayablebonusmissions",
            "skipmainmenu", "startingcoins",
            "bugfixes", "restorewaspdestroydialog",
            "antialiasing", "hovercarrefraction", "lensflare", "spheremaps",
            "framelimiter", "frameratecounter", "aspectratiosupport",
            "letterbox",
            "interiorjumping", "interiorkicking", "interiorsprinting",
            "nointroductionmovies", "skippablefmvs", "skippablestartcameras",
            "flippablecars", "noexplosionexitdelay", "nofastcarreset",
            "onetapplayercardeath",
            "nocoins", "nogags", "nohitandrunmusic", "nohitandrun",
            "nopedestrians", "nosuppresseddrivers", "notraffic", "nowrenches"
        };
        for( std::size_t i = 0; i < rows.size() && i < 47; ++i )
        {
            CHECK_EQ( rows[ i ].id, std::string( expectedIds[ i ] ) );
            CHECK( rows[ i ].builtin );
            CHECK( !rows[ i ].title.empty() );
            CHECK( !rows[ i ].description.empty() );
        }

        // The Hacks tab hides "Parcial" wording; its detailed status stays
        // available to the compatibility/dependencies window.
        bool anyPartialInHacksTab = false;
        for( std::size_t i = 0; i < rows.size(); ++i )
        {
            const std::string& status = rows[ i ].statusLabel;
            const std::string& description = rows[ i ].description;
            if( status.find( "PARCIAL" ) != std::string::npos ||
                status.find( "Parcial" ) != std::string::npos ||
                status.find( "parcial" ) != std::string::npos ||
                description.find( "PARCIAL" ) != std::string::npos ||
                description.find( "Parcial" ) != std::string::npos ||
                description.find( "parcial" ) != std::string::npos )
            {
                anyPartialInHacksTab = true;
            }
        }
        CHECK( !anyPartialInHacksTab );
        bool hasHiddenFeature = false;
        for( std::size_t i = 0; i < rows.size(); ++i )
        {
            if( rows[ i ].id == "customfiles" || rows[ i ].id == "customtext" ||
                rows[ i ].id == "customlimits" || rows[ i ].id == "luasupport" ||
                rows[ i ].id == "hacksupport" || rows[ i ].id == "direct3d9" )
            {
                hasHiddenFeature = true;
            }
        }
        CHECK( !hasHiddenFeature );

        const HackRow* noCheats = rows.empty() ? NULL : &rows[ 0 ];
        const HackRow* noJump = NULL;
        const HackRow* bugFixes = NULL;
        const HackRow* restoreWasp = NULL;
        const HackRow* lensFlare = NULL;
        const HackRow* refraction = NULL;
        const HackRow* sphereMaps = NULL;
        const HackRow* freeCamera = NULL;
        const HackRow* frameLimiter = NULL;
        const HackRow* aspectRatioSupport = NULL;
        const HackRow* letterbox = NULL;
        const HackRow* noTrafficHack = NULL;
        for( std::size_t i = 0; i < rows.size(); ++i )
        {
            if( rows[ i ].id == "nojumplimit" ) noJump = &rows[ i ];
            if( rows[ i ].id == "bugfixes" ) bugFixes = &rows[ i ];
            if( rows[ i ].id == "restorewaspdestroydialog" ) restoreWasp = &rows[ i ];
            if( rows[ i ].id == "lensflare" ) lensFlare = &rows[ i ];
            if( rows[ i ].id == "hovercarrefraction" ) refraction = &rows[ i ];
            if( rows[ i ].id == "spheremaps" ) sphereMaps = &rows[ i ];
            if( rows[ i ].id == "freecamera" ) freeCamera = &rows[ i ];
            if( rows[ i ].id == "framelimiter" ) frameLimiter = &rows[ i ];
            if( rows[ i ].id == "aspectratiosupport" ) aspectRatioSupport = &rows[ i ];
            if( rows[ i ].id == "letterbox" ) letterbox = &rows[ i ];
            if( rows[ i ].id == "notraffic" ) noTrafficHack = &rows[ i ];
        }
        CHECK( noCheats != NULL );
        CHECK( noJump != NULL );
        CHECK( bugFixes != NULL );
        CHECK( restoreWasp != NULL );
        CHECK( lensFlare != NULL );
        CHECK( refraction != NULL );
        CHECK( sphereMaps != NULL );
        CHECK( freeCamera != NULL );
        CHECK( frameLimiter != NULL );
        CHECK( aspectRatioSupport != NULL );
        CHECK( letterbox != NULL );
        CHECK( noTrafficHack != NULL );
        if( noCheats != NULL )
        {
            CHECK_EQ( noCheats->category, std::string( "Cheats Mods" ) );
            CHECK( noCheats->status == CapabilityStatus::Partial );
            CHECK( noCheats->canToggle );
            CHECK( !noCheats->hasOptions );
        }
        if( freeCamera != NULL )
        {
            CHECK( freeCamera->hasOptions );
            const std::vector< MobileModLoader::Ui::HackOptionDefinition >
                freeOptions = MobileModLoader::Ui::GetHackOptionDefinitions(
                    ModHackIds::FreeCamera );
            CHECK_EQ( static_cast< unsigned int >( freeOptions.size() ), 5u );
            CHECK( MobileModLoader::Ui::HackHasOptions(
                ModHackIds::FreeCamera ) );
        }
        if( frameLimiter != NULL )
        {
            CHECK( frameLimiter->hasOptions );
        }
        if( aspectRatioSupport != NULL )
        {
            CHECK_EQ( aspectRatioSupport->category, std::string( "Graphics" ) );
            CHECK( aspectRatioSupport->status == CapabilityStatus::Partial );
            CHECK( aspectRatioSupport->canToggle );
            CHECK( aspectRatioSupport->hasOptions );
            CHECK( !aspectRatioSupport->active );
        }
        if( letterbox != NULL )
        {
            CHECK_EQ( letterbox->category, std::string( "Graphics" ) );
            CHECK( letterbox->status == CapabilityStatus::Partial );
            CHECK( letterbox->canToggle );
            CHECK( letterbox->hasOptions );
            CHECK( !letterbox->active );
        }
        if( noTrafficHack != NULL )
        {
            CHECK( !noTrafficHack->hasOptions );
            CHECK( !MobileModLoader::Ui::HackHasOptions(
                ModHackIds::NoTraffic ) );
        }
        // Unsupported rows never expose an unlocked gear.
        if( refraction != NULL )
        {
            CHECK( !refraction->hasOptions );
        }
        if( sphereMaps != NULL )
        {
            CHECK( !sphereMaps->hasOptions );
        }
        if( bugFixes != NULL )
        {
            CHECK_EQ( bugFixes->category, std::string( "Bugs Fixes" ) );
            CHECK( bugFixes->status == CapabilityStatus::Partial );
            CHECK( bugFixes->canToggle );
        }
        if( restoreWasp != NULL )
        {
            CHECK_EQ( restoreWasp->category, std::string( "Bugs Fixes" ) );
            CHECK( restoreWasp->status == CapabilityStatus::Partial );
            CHECK( restoreWasp->canToggle );
        }
        if( refraction != NULL )
        {
            CHECK( refraction->status == CapabilityStatus::Partial );
            CHECK( refraction->canToggle );
        }
        if( sphereMaps != NULL )
        {
            CHECK( sphereMaps->status == CapabilityStatus::Unsupported );
        }
        CHECK_EQ( model.GetCount(),
                  static_cast< unsigned int >( rows.size() ) );
        // Without a settings store no built-in hack is reported active.
        CHECK_EQ( model.GetActiveCount(), 0u );
        CHECK_EQ( model.GetUnavailableCount(), 1u );

        // With persisted settings, switches reflect the stored values.
        ModSettings settings;
        settings.SetHackEnabled( "NoJumpLimit", true );
        settings.SetHackEnabled( "LensFlare", false );
        model.SetSource( MobileModLoader::HackRegistry::GetInstance(), mods,
                         &settings );
        const HackRow* activeNoJump = NULL;
        const HackRow* disabledLens = NULL;
        for( std::size_t i = 0; i < model.GetRows().size(); ++i )
        {
            if( model.GetRows()[ i ].id == "nojumplimit" )
                activeNoJump = &model.GetRows()[ i ];
            if( model.GetRows()[ i ].id == "lensflare" )
                disabledLens = &model.GetRows()[ i ];
        }
        CHECK( activeNoJump != NULL );
        CHECK( disabledLens != NULL );
        if( activeNoJump != NULL )
        {
            CHECK( activeNoJump->active );
            CHECK( activeNoJump->switchOn );
            CHECK_EQ( activeNoJump->statusLabel,
                      std::string( "HABILITADO" ) );
        }
        if( disabledLens != NULL )
        {
            CHECK( !disabledLens->active );
            CHECK( !disabledLens->switchOn );
            CHECK_EQ( disabledLens->statusLabel,
                      std::string( "DESHABILITADO" ) );
        }
        // NoJumpLimit plus BugFixes, FrameLimiter and HoverCarRefraction
        // (enabled by default) are active.
        CHECK_EQ( model.GetActiveCount(), 4u );

        // FCM's OptionalHack activates Restore Wasp Destroy Dialog by default
        // while still allowing the user to toggle it off explicitly.
        mods[ 0 ].capabilities.optionalHacks.push_back(
            "RestoreWaspDestroyDialog" );
        model.SetSource( MobileModLoader::HackRegistry::GetInstance(), mods,
                         &settings );
        const HackRow* activeRestoreWasp = NULL;
        for( std::size_t i = 0; i < model.GetRows().size(); ++i )
        {
            if( model.GetRows()[ i ].id == "restorewaspdestroydialog" )
                activeRestoreWasp = &model.GetRows()[ i ];
        }
        CHECK( activeRestoreWasp != NULL );
        if( activeRestoreWasp != NULL )
        {
            CHECK( activeRestoreWasp->active );
            CHECK( activeRestoreWasp->switchOn );
            CHECK( activeRestoreWasp->activatedBy.find(
                       "FCM Full Game Plus" ) != std::string::npos );
        }
        CHECK_EQ( model.GetActiveCount(), 5u );
        settings.SetHackEnabled( "RestoreWaspDestroyDialog", false );
        model.SetSource( MobileModLoader::HackRegistry::GetInstance(), mods,
                         &settings );
        if( activeRestoreWasp != NULL )
        {
            bool restoreOff = true;
            for( std::size_t i = 0; i < model.GetRows().size(); ++i )
            {
                if( model.GetRows()[ i ].id == "restorewaspdestroydialog" )
                {
                    restoreOff = !model.GetRows()[ i ].active &&
                                 !model.GetRows()[ i ].switchOn;
                }
            }
            CHECK( restoreOff );
        }
        CHECK_EQ( model.GetActiveCount(), 4u );

        // Disabling the mod leaves no active hacks behind and never exposes
        // the hidden mod-feature rows.
        mods[ 0 ].enabled = false;
        model.SetSource( MobileModLoader::HackRegistry::GetInstance(), mods,
                         &settings );
        CHECK_EQ( model.GetCount(), static_cast< unsigned int >( 47 ) );
        CHECK_EQ( model.GetActiveCount(), 4u ); // settings toggle NoJumpLimit + default BugFixes + FrameLimiter + HoverCarRefraction

        // Grouped Hacks layout: category headers insert vertical spacing and
        // hit testing follows the same item rectangles.
        Model ui;
        ui.SetViewport( 1280.0f, 720.0f );
        ui.SetSection( Section::Hacks );
        const std::vector< unsigned int > groups = {
            0, 7, 19, 21, 29, 32, 35, 39
        };
        ui.SetItemCount( 47 );
        ui.SetListGroups( groups );
        CHECK_EQ( ui.GetListGroupCount(), static_cast< unsigned int >( 8 ) );
        const Rect firstHeader = ui.GetGroupHeaderRect( 0 );
        const Rect firstItem = ui.GetItemRect( 0 );
        CHECK( firstItem.y > firstHeader.y );
        const Rect lastOfFirst = ui.GetItemRect( 6 );
        const Rect secondHeader = ui.GetGroupHeaderRect( 1 );
        const Rect firstOfSecond = ui.GetItemRect( 7 );
        CHECK( secondHeader.y > lastOfFirst.Bottom() );
        CHECK( firstOfSecond.y > secondHeader.Bottom() );
        CHECK( ui.GetMaxScroll() > 0.0f );
        ui.SetScrollOffset( 900.0f );
        const Rect seventhSwitch = ui.GetItemSwitchRect( 7 );
        const Hit seventhHit = ui.HitTest(
            seventhSwitch.x + seventhSwitch.width * 0.5f,
            seventhSwitch.y + seventhSwitch.height * 0.5f );
        CHECK( seventhHit.action == Action::ToggleHack );
        CHECK_EQ( seventhHit.index, 7 );
        ui.SetListGroups( std::vector< unsigned int >() );
        ui.SetScrollOffset( 0.0f );
        CHECK_EQ( ui.GetListGroupCount(), 0u );
        CHECK( ui.GetItemRect( 0 ).y == ui.GetLayout().listArea.y );
    }

    void TestBuiltinHacks()
    {
        using MobileModLoader::CapabilityStatus;
        using MobileModLoader::HackRegistry;
        using MobileModLoader::ModSettings;
        using MobileModLoader::Ui::Action;
        using MobileModLoader::Ui::HackListModel;
        using MobileModLoader::Ui::HackRow;
        using MobileModLoader::Ui::Model;
        using MobileModLoader::Ui::Section;

        const HackRegistry& registry = HackRegistry::GetInstance();
        const HackRegistry::Entry* noCheats = registry.Find( "NoCheats" );
        CHECK( noCheats != NULL );
        if( noCheats != NULL )
        {
            CHECK( noCheats->builtin );
            CHECK_EQ( noCheats->category, std::string( "Cheats Mods" ) );
            CHECK( noCheats->status == CapabilityStatus::Partial );
            CHECK_EQ( noCheats->title, std::string( "No Cheats" ) );
        }
        const HackRegistry::Entry* noJump = registry.Find( "NoJumpLimit" );
        CHECK( noJump != NULL );
        if( noJump != NULL )
        {
            CHECK( noJump->builtin );
            CHECK_EQ( noJump->category, std::string( "Cheats Mods" ) );
            CHECK( noJump->status == CapabilityStatus::Partial );
            CHECK( !noJump->enabledByDefault );
        }
        const HackRegistry::Entry* lensFlare = registry.Find( "LensFlare" );
        CHECK( lensFlare != NULL );
        if( lensFlare != NULL )
        {
            CHECK( lensFlare->builtin );
            CHECK_EQ( lensFlare->category, std::string( "Graphics" ) );
            CHECK( lensFlare->enabledByDefault );
        }
        const HackRegistry::Entry* refraction =
            registry.Find( "HoverCarRefraction" );
        CHECK( refraction != NULL );
        if( refraction != NULL )
        {
            CHECK( refraction->status == CapabilityStatus::Partial );
            CHECK( refraction->builtin );
            CHECK( refraction->enabledByDefault );
        }
        const HackRegistry::Entry* bugFixes = registry.Find( "BugFixes" );
        CHECK( bugFixes != NULL );
        if( bugFixes != NULL )
        {
            CHECK( bugFixes->builtin );
            CHECK_EQ( bugFixes->category, std::string( "Bugs Fixes" ) );
            CHECK( bugFixes->enabledByDefault );
            CHECK( bugFixes->status == CapabilityStatus::Partial );
        }
        const HackRegistry::Entry* restoreWasp =
            registry.Find( "RestoreWaspDestroyDialog" );
        CHECK( restoreWasp != NULL );
        if( restoreWasp != NULL )
        {
            CHECK( restoreWasp->builtin );
            CHECK_EQ( restoreWasp->category, std::string( "Bugs Fixes" ) );
            CHECK( !restoreWasp->enabledByDefault );
            CHECK( restoreWasp->status == CapabilityStatus::Partial );
        }
        const HackRegistry::Entry* orbitCamera =
            registry.Find( "OrbitCamera" );
        CHECK( orbitCamera != NULL );
        if( orbitCamera != NULL )
        {
            CHECK( orbitCamera->builtin );
            CHECK_EQ( orbitCamera->category, std::string( "Gameplay" ) );
            CHECK_EQ( orbitCamera->title, std::string( "On Foot Orbit Camera" ) );
            CHECK( !orbitCamera->enabledByDefault );
            CHECK( orbitCamera->status == CapabilityStatus::Partial );
            CHECK( orbitCamera->visibleInHacksTab );
        }
        const HackRegistry::Entry* aspectRatio =
            registry.Find( ModHackIds::AspectRatioSupport );
        CHECK( aspectRatio != NULL );
        if( aspectRatio != NULL )
        {
            CHECK( aspectRatio->builtin );
            CHECK_EQ( aspectRatio->category, std::string( "Graphics" ) );
            CHECK_EQ( aspectRatio->title, std::string( "Aspect Ratio Support" ) );
            CHECK( !aspectRatio->enabledByDefault );
            CHECK( aspectRatio->status == CapabilityStatus::Partial );
            CHECK( aspectRatio->visibleInHacksTab );
        }
        const HackRegistry::Entry* letterbox =
            registry.Find( ModHackIds::Letterbox );
        CHECK( letterbox != NULL );
        if( letterbox != NULL )
        {
            CHECK( letterbox->builtin );
            CHECK_EQ( letterbox->category, std::string( "Graphics" ) );
            CHECK_EQ( letterbox->title, std::string( "Letterbox" ) );
            CHECK( !letterbox->enabledByDefault );
            CHECK( letterbox->status == CapabilityStatus::Partial );
            CHECK( letterbox->visibleInHacksTab );
            const MobileModLoader::HackResolution resolution =
                registry.Resolve( std::vector< std::string >(
                    1, ModHackIds::Letterbox ) );
            CHECK( resolution.Find( ModHackIds::AspectRatioSupport ) != NULL );
        }

        const std::vector< HackRegistry::Entry > entries = registry.GetEntries();
        int builtinCount = 0;
        int categoryCounts[ 8 ] = { 0, 0, 0, 0, 0, 0, 0, 0 };
        const char* categories[ 8 ] = {
            "Cheats Mods", "Gameplay", "Bugs Fixes", "Graphics",
            "Interior Mods", "Movies", "Vehicles", "World"
        };
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !entries[ i ].builtin )
            {
                continue;
            }
            ++builtinCount;
            for( int c = 0; c < 8; ++c )
            {
                if( entries[ i ].category == categories[ c ] )
                {
                    ++categoryCounts[ c ];
                }
            }
        }
        CHECK_EQ( builtinCount, 47 );
        CHECK_EQ( categoryCounts[ 0 ], 7 );
        CHECK_EQ( categoryCounts[ 1 ], 12 );
        CHECK_EQ( categoryCounts[ 2 ], 2 );
        CHECK_EQ( categoryCounts[ 3 ], 8 );
        CHECK_EQ( categoryCounts[ 4 ], 3 );
        CHECK_EQ( categoryCounts[ 5 ], 3 );
        CHECK_EQ( categoryCounts[ 6 ], 4 );
        CHECK_EQ( categoryCounts[ 7 ], 8 );

        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string path = dir + "/ModLoader.ini";
        ModSettings settings;
        CHECK( settings.Load( path ) );
        CHECK( !settings.IsHackEnabled( "NoTraffic", false ) );
        CHECK( settings.IsHackEnabled( "LensFlare", true ) );
        settings.SetHackEnabled( "NoTraffic", true );
        settings.SetHackEnabled( "NoJumpLimit", true );
        CHECK( settings.SetHackOption( "StartingCoins", "StartingCoins", "2500" ) );
        CHECK( settings.Save() );

        ModSettings loaded;
        CHECK( loaded.Load( path ) );
        CHECK( loaded.IsHackEnabled( "NoTraffic", false ) );
        CHECK( loaded.IsHackEnabled( "NoJumpLimit", false ) );
        std::string option;
        CHECK( loaded.GetHackOption( "StartingCoins", "StartingCoins", option ) );
        CHECK_EQ( option, std::string( "2500" ) );
        CHECK( !loaded.GetHackOption( "Missing", "Key", option ) );

        std::vector< MobileModLoader::ModInfo > mods;
        HackListModel model;
        model.SetSource( registry, mods, &loaded );
        const HackRow* noTraffic = NULL;
        const HackRow* lensRow = NULL;
        const HackRow* sphereRow = NULL;
        for( std::size_t i = 0; i < model.GetRows().size(); ++i )
        {
            const HackRow& row = model.GetRows()[ i ];
            if( row.id == "notraffic" ) noTraffic = &row;
            if( row.id == "lensflare" ) lensRow = &row;
            if( row.id == "spheremaps" ) sphereRow = &row;
        }
        CHECK( noTraffic != NULL );
        CHECK( lensRow != NULL );
        CHECK( sphereRow != NULL );
        if( noTraffic != NULL )
        {
            CHECK( noTraffic->builtin );
            CHECK( noTraffic->canToggle );
            CHECK( noTraffic->active );
            CHECK( noTraffic->switchOn );
            CHECK_EQ( noTraffic->category, std::string( "World" ) );
        }
        if( lensRow != NULL )
        {
            CHECK( lensRow->active );
            CHECK( lensRow->switchOn );
        }
        if( sphereRow != NULL )
        {
            CHECK( !sphereRow->canToggle );
            CHECK( !sphereRow->switchOn );
        }
        CHECK( !model.GetRows().empty() );
        CHECK_EQ( model.GetRows()[ 0 ].category, std::string( "Cheats Mods" ) );

        Model ui;
        ui.SetViewport( 1280.0f, 720.0f );
        ui.SetSection( Section::Hacks );
        ui.SetItemCount( model.GetCount() );
        const MobileModLoader::Ui::Rect hackSwitch = ui.GetItemSwitchRect( 0 );
        const MobileModLoader::Ui::Hit hit = ui.HitTest(
            hackSwitch.x + hackSwitch.width * 0.5f,
            hackSwitch.y + hackSwitch.height * 0.5f );
        CHECK( hit.action == Action::ToggleHack );
        CHECK( hit.index == 0 );

        RemoveTree( dir );
    }

    void TestPointerController()
    {
        using MobileModLoader::Ui::Action;
        using MobileModLoader::Ui::Model;
        using MobileModLoader::Ui::PointerController;

        Model model;
        model.SetViewport( 1280.0f, 720.0f );
        PointerController pointer;

        // Tap on JUGAR.
        const MobileModLoader::Ui::Rect play = model.GetLayout().playButton;
        pointer.OnDown( model, play.x + 2.0f, play.y + 2.0f );
        CHECK( pointer.OnUp( model, play.x + 3.0f, play.y + 3.0f ).action == Action::Play );

        // Press starts on a sidebar section but ends elsewhere: no action.
        const MobileModLoader::Ui::Rect section = model.GetLayout().sectionItems[ 1 ];
        pointer.OnDown( model, section.x + 2.0f, section.y + 2.0f );
        CHECK( pointer.OnUp( model, model.GetLayout().playButton.x + 2.0f,
                             model.GetLayout().playButton.y + 2.0f ).action == Action::None );

        // Drag inside the list scrolls and does not activate an item.
        model.SetItemCount( 20 );
        const MobileModLoader::Ui::Rect list = model.GetLayout().listArea;
        const float startY = list.y + 40.0f;
        pointer.OnDown( model, list.x + 20.0f, startY );
        CHECK( pointer.IsActive() );
        pointer.OnMove( model, list.x + 20.0f, startY - 60.0f );
        CHECK( pointer.IsScrolling() );
        CHECK( model.GetScrollOffset() > 0.0f );
        CHECK( pointer.OnUp( model, list.x + 20.0f, startY - 60.0f ).action == Action::None );
        CHECK( !pointer.IsActive() );
    }

    void TestSha256()
    {
        using MobileModLoader::Sha256;
        CHECK_EQ( Sha256::HashString( "" ),
                  "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855" );
        CHECK_EQ( Sha256::HashString( "abc" ),
                  "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" );
        CHECK_EQ( Sha256::HashString( "The quick brown fox jumps over the lazy dog" ),
                  "d7a8fbb307d7809469ca9abcb0082e4f8d5651e46d3cdb762d02d0bf37c9e592" );
    }

    void TestLoadOrder()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string path = dir + "/ModLoader.ini";

        MobileModLoader::ModSettings settings;
        CHECK( settings.Load( path ) );
        CHECK( !settings.IsCompactSidebar() ); // default is expanded
        CHECK( !settings.IsModDependencyButtonVisible() );
        settings.SetCompactSidebar( true );
        CHECK( settings.IsCompactSidebar() );
        settings.SetModDependencyButtonVisible( true );
        CHECK( settings.IsModDependencyButtonVisible() );
        CHECK( settings.Save() );
        {
            MobileModLoader::ModSettings reloaded;
            CHECK( reloaded.Load( path ) );
            CHECK( reloaded.IsCompactSidebar() );
            CHECK( reloaded.IsModDependencyButtonVisible() );
            reloaded.SetCompactSidebar( false );
            reloaded.SetModDependencyButtonVisible( false );
            CHECK( reloaded.Save() );
            MobileModLoader::ModSettings expanded;
            CHECK( expanded.Load( path ) );
            CHECK( !expanded.IsCompactSidebar() );
            CHECK( !expanded.IsModDependencyButtonVisible() );
        }
        CHECK( settings.SetLoadOrder( { "b.lmlm", "a.lmlm" } ) );
        CHECK( !settings.SetLoadOrder( { "b.lmlm", "a.lmlm" } ) ); // no change
        // Deduplicates keeping the last occurrence: [b, a] (unchanged).
        CHECK( !settings.SetLoadOrder( { "a.lmlm", "b.lmlm", "a.lmlm" } ) );
        CHECK_EQ( settings.GetLoadOrder().size(), static_cast< std::size_t >( 2 ) );
        CHECK_EQ( settings.GetLoadOrder()[ 0 ], "b.lmlm" );
        CHECK_EQ( settings.GetLoadOrder()[ 1 ], "a.lmlm" );
        CHECK( settings.SetLoadOrder( { "c.lmlm", "b.lmlm", "c.lmlm" } ) );
        CHECK_EQ( settings.GetLoadOrder()[ 0 ], "b.lmlm" );
        CHECK_EQ( settings.GetLoadOrder()[ 1 ], "c.lmlm" );

        std::vector< std::string > known;
        known.push_back( "a.lmlm" );
        known.push_back( "b.lmlm" );
        known.push_back( "c.lmlm" );
        const std::vector< std::string > effective =
            settings.GetEffectiveLoadOrder( known );
        CHECK_EQ( effective.size(), static_cast< std::size_t >( 3 ) );
        CHECK_EQ( effective[ 0 ], "b.lmlm" );
        CHECK_EQ( effective[ 1 ], "c.lmlm" );
        CHECK_EQ( effective[ 2 ], "a.lmlm" );

        // A missing mod is a tombstone: excluded while absent, restored later.
        known.clear();
        known.push_back( "a.lmlm" );
        known.push_back( "c.lmlm" );
        CHECK_EQ( settings.GetEffectiveLoadOrder( known ).size(),
                  static_cast< std::size_t >( 2 ) );

        CHECK( settings.Save() );
        MobileModLoader::ModSettings reloaded;
        CHECK( reloaded.Load( path ) );
        CHECK_EQ( reloaded.GetLoadOrder().size(), static_cast< std::size_t >( 2 ) );

        // Duplicate entries on disk: last one wins.
        CHECK( WriteFile( path,
            "[LoadOrder]\nMod=a.lmlm\nMod=b.lmlm\nMod=a.lmlm\n" ) );
        MobileModLoader::ModSettings duplicates;
        CHECK( duplicates.Load( path ) );
        CHECK_EQ( duplicates.GetLoadOrder().size(), static_cast< std::size_t >( 2 ) );
        CHECK_EQ( duplicates.GetLoadOrder()[ 0 ], "b.lmlm" );
        CHECK_EQ( duplicates.GetLoadOrder()[ 1 ], "a.lmlm" );

        RemoveTree( dir );
    }

    void TestContentDigestChange()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Digest\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/x.p3d", "AAAA" } );
        const std::string archivePath = dir + "/digest.lmlm";
        CHECK( writer.Write( archivePath, files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "digest.lmlm", true ) );

        std::map< std::string, std::string > cache;
        const MobileModLoader::BuildInputs before =
            MobileModLoader::ModContentRegistry::CollectInputs( manager, cache );
        CHECK_EQ( before.archives.size(), static_cast< std::size_t >( 1 ) );
        CHECK_EQ( before.archives[ 0 ].sha256.size(), static_cast< std::size_t >( 64 ) );

        struct stat info;
        CHECK( stat( archivePath.c_str(), &info ) == 0 );
        std::vector< unsigned char > bytes;
        {
            std::ifstream input( archivePath.c_str(), std::ios::in | std::ios::binary );
            bytes.assign( std::istreambuf_iterator< char >( input ),
                          std::istreambuf_iterator< char >() );
        }
        CHECK( !bytes.empty() );
        bytes[ bytes.size() - 1 ] ^= 0xFF; // same size, different content
        {
            std::ofstream output( archivePath.c_str(),
                                  std::ios::out | std::ios::binary | std::ios::trunc );
            output.write( reinterpret_cast< const char* >( &bytes[ 0 ] ),
                          static_cast< std::streamsize >( bytes.size() ) );
        }
#if defined( _WIN32 )
        struct _utimbuf times;
        times.actime = info.st_atime;
        times.modtime = info.st_mtime;
        CHECK( _utime( archivePath.c_str(), &times ) == 0 );
#else
        struct utimbuf times;
        times.actime = info.st_atime;
        times.modtime = info.st_mtime;
        CHECK( utime( archivePath.c_str(), &times ) == 0 );
#endif

        // Fresh cache: the content digest is recomputed and detects the change
        // even though size and mtime were restored.
        std::map< std::string, std::string > freshCache;
        const MobileModLoader::BuildInputs after =
            MobileModLoader::ModContentRegistry::CollectInputs( manager, freshCache );
        CHECK_EQ( after.archives[ 0 ].size, before.archives[ 0 ].size );
        CHECK_EQ( after.archives[ 0 ].mtime, before.archives[ 0 ].mtime );
        CHECK( after.archives[ 0 ].sha256 != before.archives[ 0 ].sha256 );
        CHECK( !( after == before ) );
        CHECK( after.Fingerprint() != before.Fingerprint() );

        RemoveTree( dir );
    }

    void TestModSettings()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string path = dir + "/ModLoader.ini";

        MobileModLoader::ModSettings settings;
        CHECK( settings.Load( path ) );
        CHECK( settings.HasStorage() );
        CHECK( !settings.IsEnabled( "a.lmlm" ) );

        settings.SetEnabled( "A.LMLM", true );
        settings.SetEnabled( "b.lmlm", false );
        CHECK( settings.IsDirty() );
        CHECK( settings.Save() );
        CHECK( !settings.IsDirty() );
        std::ifstream leftover( ( path + ".tmp" ).c_str() );
        CHECK( !leftover.is_open() );

        MobileModLoader::ModSettings loaded;
        CHECK( loaded.Load( path ) );
        CHECK( loaded.IsEnabled( "a.lmlm" ) );
        CHECK( !loaded.IsEnabled( "b.lmlm" ) );
        CHECK( !loaded.IsEnabled( "missing.lmlm" ) );

        CHECK( WriteFile( path,
            "[Mods]\nEnabled=x.lmlm\nDisabled=y.lmlm\nBogus=zzz\n" ) );
        MobileModLoader::ModSettings parsed;
        CHECK( parsed.Load( path ) );
        CHECK( parsed.IsEnabled( "x.lmlm" ) );
        CHECK( !parsed.IsEnabled( "y.lmlm" ) );

        std::vector< std::string > candidates;
        candidates.push_back( dir + "/does-not-exist/ModLoader.ini" );
        candidates.push_back( path );
        CHECK_EQ( MobileModLoader::ModSettings::ChoosePath( candidates ), path );

        RemoveTree( dir );
    }

    void TestUiLocalization()
    {
        using namespace MobileModLoader;
        using namespace MobileModLoader::Localization;
        using MobileModLoader::Ui::GetHackOptionDefinitions;
        using MobileModLoader::Ui::HackListModel;
        using MobileModLoader::Ui::HackOptionDefinition;
        using MobileModLoader::Ui::HackRow;

        SetLanguage( Language::Spanish );
        CHECK( GetLanguage() == Language::Spanish );
        CHECK_EQ( std::string( LanguageCode( Language::Spanish ) ),
                  std::string( "es" ) );
        CHECK_EQ( std::string( LanguageCode( Language::English ) ),
                  std::string( "en" ) );
        CHECK_EQ( std::string( LanguageCode( Language::French ) ),
                  std::string( "fr" ) );
        CHECK_EQ( std::string( LanguageCode(
                      Language::PortugueseBrazil ) ),
                  std::string( "pt" ) );
        CHECK_EQ( std::string( LanguageCode( Language::German ) ),
                  std::string( "de" ) );

        CHECK( NextLanguage( Language::Spanish ) == Language::English );
        CHECK( NextLanguage( Language::English ) == Language::French );
        CHECK( NextLanguage( Language::French ) ==
               Language::PortugueseBrazil );
        CHECK( NextLanguage( Language::PortugueseBrazil ) ==
               Language::German );
        CHECK( NextLanguage( Language::German ) == Language::Spanish );

        Language parsed = Language::Spanish;
        CHECK( ParseLanguage( "es", parsed ) );
        CHECK( parsed == Language::Spanish );
        CHECK( ParseLanguage( "EN", parsed ) );
        CHECK( parsed == Language::English );
        CHECK( ParseLanguage( "fr", parsed ) );
        CHECK( parsed == Language::French );
        CHECK( ParseLanguage( "pt-br", parsed ) );
        CHECK( parsed == Language::PortugueseBrazil );
        CHECK( ParseLanguage( "pt_BR", parsed ) );
        CHECK( parsed == Language::PortugueseBrazil );
        CHECK( ParseLanguage( "de", parsed ) );
        CHECK( parsed == Language::German );
        CHECK( !ParseLanguage( "xx", parsed ) );

        struct LanguageCase
        {
            Language language;
            const char* settings;
            const char* languageName;
            const char* noCheatsDescription;
        };
        const LanguageCase cases[] = {
            { Language::Spanish, "Ajustes", "Español",
              "Deshabilita la posibilidad de introducir códigos de trucos." },
            { Language::English, "Settings", "English",
              "Disables the ability to enter cheat codes." },
            { Language::French, "Paramètres", "Français",
              "Désactive la possibilité de saisir des codes de triche." },
            { Language::PortugueseBrazil, "Configurações",
              "Português (Brasil)",
              "Desativa a possibilidade de inserir códigos de trapaça." },
            { Language::German, "Einstellungen", "Deutsch",
              "Deaktiviert die Eingabe von Cheat-Codes." }
        };
        for( std::size_t i = 0;
             i < sizeof( cases ) / sizeof( cases[ 0 ] ); ++i )
        {
            SetLanguage( cases[ i ].language );
            CHECK_EQ( std::string( FromSpanish( "Ajustes" ) ),
                      std::string( cases[ i ].settings ) );
            CHECK_EQ( std::string( LanguageDisplayName(
                          cases[ i ].language ) ),
                      std::string( cases[ i ].languageName ) );
            CHECK_EQ( std::string( FromSpanish( "Texto desconocido" ) ),
                      std::string( "Texto desconocido" ) );

            HackListModel hacks;
            hacks.SetSource( HackRegistry::GetInstance(),
                             std::vector< ModInfo >(), NULL );
            bool foundNoCheats = false;
            const std::vector< HackRow >& rows = hacks.GetRows();
            for( std::size_t r = 0; r < rows.size(); ++r )
            {
                if( rows[ r ].id ==
                    PathUtils::ToLowerAscii(
                        std::string( ModHackIds::NoCheats ) ) )
                {
                    foundNoCheats = true;
                    CHECK_EQ( rows[ r ].title, std::string( "No Cheats" ) );
                    CHECK_EQ( rows[ r ].category,
                              std::string( "Cheats Mods" ) );
                    CHECK_EQ( rows[ r ].description,
                              std::string( cases[ i ].noCheatsDescription ) );
                }
            }
            CHECK( foundNoCheats );
        }

        SetLanguage( Language::English );
        const std::vector< HackOptionDefinition > definitions =
            GetHackOptionDefinitions( ModHackIds::AspectRatioSupport );
        bool checkedAutomatic = false;
        bool checkedRadarLabels = false;
        for( std::size_t i = 0; i < definitions.size(); ++i )
        {
            if( definitions[ i ].key == "AutomaticAspectRatio" )
            {
                checkedAutomatic = true;
                CHECK_EQ( definitions[ i ].title,
                          std::string( "Automatic aspect ratio" ) );
            }
            if( definitions[ i ].key == "HUDMapPosition" )
            {
                checkedRadarLabels = true;
                CHECK_EQ( definitions[ i ].title,
                          std::string( "Radar position" ) );
                CHECK_EQ( definitions[ i ].optionValues.size(),
                          static_cast< std::size_t >( 4 ) );
                if( definitions[ i ].optionLabels.size() == 4 )
                {
                    CHECK_EQ( definitions[ i ].optionLabels[ 0 ],
                              std::string( "Top left" ) );
                    CHECK_EQ( definitions[ i ].optionLabels[ 3 ],
                              std::string( "Bottom right" ) );
                }
            }
        }
        CHECK( checkedAutomatic );
        CHECK( checkedRadarLabels );

        // Language persists in [Interface] Language=es|en|fr|pt|de and is
        // applied when ModManager loads settings.
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( !dir.empty() )
        {
            const std::string path = dir + "/ModLoader.ini";
            ModSettings settings;
            CHECK( settings.Load( path ) );
            CHECK_EQ( settings.GetUiLanguage(), std::string( "es" ) );
            CHECK( settings.SetUiLanguage( "en" ) );
            CHECK_EQ( settings.GetUiLanguage(), std::string( "en" ) );
            CHECK( !settings.SetUiLanguage( "xx" ) );
            CHECK_EQ( settings.GetUiLanguage(), std::string( "en" ) );
            CHECK( settings.Save() );
            {
                std::ifstream saved( path.c_str() );
                const std::string contents(
                    ( std::istreambuf_iterator< char >( saved ) ),
                    std::istreambuf_iterator< char >() );
                CHECK( contents.find( "Language=en\n" ) !=
                       std::string::npos );
            }
            ModSettings reloaded;
            CHECK( reloaded.Load( path ) );
            CHECK_EQ( reloaded.GetUiLanguage(), std::string( "en" ) );

            CHECK( WriteFile( path,
                "[Interface]\nLanguage=pt-BR\n" ) );
            ModSettings alias;
            CHECK( alias.Load( path ) );
            CHECK_EQ( alias.GetUiLanguage(), std::string( "pt" ) );

            ModManager& manager = ModManager::GetInstance();
            manager.SetModsDirectory( std::string() );
            CHECK( manager.LoadModSettings( path ) );
            CHECK_EQ( manager.GetUiLanguage(), std::string( "pt" ) );
            CHECK( GetLanguage() == Language::PortugueseBrazil );
            CHECK( manager.SetUiLanguage( "en" ) );
            CHECK_EQ( manager.GetUiLanguage(), std::string( "en" ) );
            CHECK( GetLanguage() == Language::English );
            CHECK( !manager.SetUiLanguage( "klingon" ) );
            CHECK_EQ( manager.GetUiLanguage(), std::string( "en" ) );
            CHECK( GetLanguage() == Language::English );
            CHECK( manager.SetUiLanguage( "de" ) );
            CHECK( GetLanguage() == Language::German );
            CHECK( manager.LoadModSettings( path ) );
            CHECK( GetLanguage() == Language::German );
            CHECK( !manager.SetUiLanguage( "esx" ) );
            CHECK( GetLanguage() == Language::German );

#if !defined( _WIN32 )
            const std::string readonlyDir = dir + "/readonly";
            CHECK( mkdir( readonlyDir.c_str(), 0700 ) == 0 );
            CHECK( manager.LoadModSettings(
                readonlyDir + "/ModLoader.ini" ) );
            CHECK( GetLanguage() == Language::Spanish );
            CHECK( chmod( readonlyDir.c_str(), 0500 ) == 0 );
            CHECK( !manager.SetUiLanguage( "fr" ) );
            CHECK_EQ( manager.GetUiLanguage(), std::string( "es" ) );
            CHECK( GetLanguage() == Language::Spanish );
            CHECK( chmod( readonlyDir.c_str(), 0700 ) == 0 );
#endif
            manager.LoadModSettings( std::string() );
            SetLanguage( Language::Spanish );
            RemoveTree( dir );
        }
        SetLanguage( Language::Spanish );
    }

    void TestModListModel()
    {
        using MobileModLoader::ModInfo;
        using MobileModLoader::Ui::Filter;
        using MobileModLoader::Ui::ModListModel;
        using MobileModLoader::Ui::Sort;

        ModInfo alpha;
        alpha.fileName = "alpha.lmlm";
        alpha.metadata.name = "Alpha";
        alpha.metadata.author = "Bob";
        alpha.valid = true;
        alpha.enabled = true;

        ModInfo beta;
        beta.fileName = "beta.lmlm";
        beta.metadata.name = "Beta";
        beta.metadata.author = "Zed";
        beta.valid = true;
        beta.enabled = false;

        ModInfo gamma;
        gamma.fileName = "gamma.lmlm";
        gamma.metadata.name = "Gamma";
        gamma.metadata.author = "Alice";
        gamma.valid = true;
        gamma.enabled = false;

        ModInfo broken;
        broken.fileName = "broken.lmlm";
        broken.valid = false;
        broken.enabled = false;

        std::vector< ModInfo > mods;
        mods.push_back( beta );
        mods.push_back( alpha );
        mods.push_back( broken );
        mods.push_back( gamma );

        ModListModel list;
        list.SetSource( mods );
        CHECK_EQ( static_cast< unsigned int >( list.GetTotalCount() ), 3u );
        CHECK_EQ( static_cast< unsigned int >( list.GetEnabledCount() ), 1u );
        CHECK_EQ( static_cast< unsigned int >( list.GetErrorCount() ), 1u );
        CHECK_EQ( static_cast< unsigned int >( list.GetVisible().size() ), 4u );
        CHECK_EQ( list.GetVisible()[ 0 ]->fileName, "alpha.lmlm" ); // NOMBRE

        list.SetFilter( Filter::Enabled );
        CHECK_EQ( static_cast< unsigned int >( list.GetVisible().size() ), 1u );
        CHECK_EQ( list.GetVisible()[ 0 ]->fileName, "alpha.lmlm" );

        list.CycleFilter();
        CHECK( list.GetFilter() == Filter::All );
        list.CycleFilter();
        CHECK( list.GetFilter() == Filter::Enabled );
        list.SetFilter( Filter::All );
        list.SetSort( Sort::Author );
        CHECK_EQ( list.GetVisible()[ 0 ]->fileName, "broken.lmlm" ); // autor vacío
        CHECK_EQ( list.GetVisible()[ 1 ]->fileName, "gamma.lmlm" );  // Alice
        CHECK_EQ( list.GetVisible()[ 2 ]->fileName, "alpha.lmlm" );  // Bob
        CHECK_EQ( list.GetVisible()[ 3 ]->fileName, "beta.lmlm" );   // Zed

        list.CycleSort();
        CHECK( list.GetSort() == Sort::File );
        list.CycleSort();
        CHECK( list.GetSort() == Sort::Name );
    }

    std::size_t CountCodePoints( const std::string& text )
    {
        std::size_t count = 0;
        std::size_t position = 0;
        while( position < text.size() )
        {
            unsigned int codepoint = 0;
            position = MobileModLoader::Ui::DecodeUtf8( text, position, codepoint );
            ++count;
        }
        return count;
    }

    // Encodes UTF-8 text as UTF-16LE with a BOM, the format the launcher's
    // CustomText INIs use.
    std::string ToUtf16Le( const std::string& text )
    {
        std::string out( "\xFF\xFE", 2 );
        std::size_t position = 0;
        while( position < text.size() )
        {
            unsigned int codepoint = 0;
            position = MobileModLoader::Ui::DecodeUtf8( text, position, codepoint );
            if( codepoint <= 0xFFFF )
            {
                out += static_cast< char >( codepoint & 0xFF );
                out += static_cast< char >( ( codepoint >> 8 ) & 0xFF );
            }
            else
            {
                const unsigned int value = codepoint - 0x10000;
                const unsigned int high = 0xD800 + ( value >> 10 );
                const unsigned int low = 0xDC00 + ( value & 0x3FF );
                out += static_cast< char >( high & 0xFF );
                out += static_cast< char >( ( high >> 8 ) & 0xFF );
                out += static_cast< char >( low & 0xFF );
                out += static_cast< char >( ( low >> 8 ) & 0xFF );
            }
        }
        return out;
    }

    void TestCardTextLimits()
    {
        using MobileModLoader::Ui::TruncateByCharacters;
        using MobileModLoader::Ui::kMaxCardTextCharacters;

        // 55 characters: unchanged.
        const std::string text55 =
            "Compact card text with exactly fifty-five characters ok";
        CHECK_EQ( text55.size(), static_cast< std::size_t >( 55 ) );
        CHECK_EQ( TruncateByCharacters( text55, kMaxCardTextCharacters ), text55 );

        // Exactly 70 characters: unchanged, no ellipsis.
        const std::string text70( 70, 'x' );
        CHECK_EQ( TruncateByCharacters( text70, kMaxCardTextCharacters ), text70 );

        // More than 70: 70 total, ellipsis included.
        const std::string original =
            "A comprehensive collection of additional costumes for Homer and other characters in the game";
        const std::string truncated =
            TruncateByCharacters( original, kMaxCardTextCharacters );
        CHECK_EQ( CountCodePoints( truncated ), kMaxCardTextCharacters );
        CHECK_EQ( truncated.substr( truncated.size() - 3 ), std::string( "..." ) );
        CHECK_EQ( truncated.substr( 0, 67 ), original.substr( 0, 67 ) );

        // Spaces count as characters.
        const std::string spaced = std::string( 68, ' ' ) + "abcdef";
        const std::string spacedCut = TruncateByCharacters( spaced, kMaxCardTextCharacters );
        CHECK_EQ( CountCodePoints( spacedCut ), kMaxCardTextCharacters );
        CHECK_EQ( spacedCut.substr( 0, 10 ), std::string( 10, ' ' ) );

        // Spanish accents count as one character each, not as two bytes.
        const char* accents[] = { "á", "é", "í", "ó", "ú", "ñ" };
        std::string accented;
        for( int i = 0; i < 70; ++i )
        {
            accented += accents[ i % 6 ];
        }
        CHECK( accented.size() > 70 );
        CHECK_EQ( TruncateByCharacters( accented, kMaxCardTextCharacters ), accented );

        const std::string accentedPlusOne = accented + "z";
        const std::string accentedCut =
            TruncateByCharacters( accentedPlusOne, kMaxCardTextCharacters );
        CHECK_EQ( CountCodePoints( accentedCut ), kMaxCardTextCharacters );
        CHECK_EQ( accentedCut.substr( accentedCut.size() - 3 ), std::string( "..." ) );

        // The cut never splits a UTF-8 sequence: the prefix equals the first
        // 67 code points of the original.
        std::string prefix67;
        std::size_t position = 0;
        for( int i = 0; i < 67; ++i )
        {
            unsigned int codepoint = 0;
            const std::size_t next = MobileModLoader::Ui::DecodeUtf8(
                accentedPlusOne, position, codepoint );
            prefix67 += accentedPlusOne.substr( position, next - position );
            position = next;
        }
        CHECK_EQ( accentedCut, prefix67 + "..." );

        // Punctuation and symbols.
        const std::string symbols = "!@#$%^&*()_+-=[]{};:'\",.<>/?\\|`~·…";
        CHECK_EQ( TruncateByCharacters( symbols, 100 ), symbols );

        // Short and empty descriptions.
        CHECK_EQ( TruncateByCharacters( "Ok", kMaxCardTextCharacters ), std::string( "Ok" ) );
        CHECK_EQ( TruncateByCharacters( "", kMaxCardTextCharacters ), std::string() );

        // Very small limits.
        CHECK_EQ( TruncateByCharacters( "abcdef", 0 ), std::string() );
        CHECK_EQ( TruncateByCharacters( "abcdef", 1 ), std::string( "." ) );
        CHECK_EQ( TruncateByCharacters( "abcdef", 2 ), std::string( ".." ) );
        CHECK_EQ( TruncateByCharacters( "abcdef", 3 ), std::string( "..." ) );

        // After the character limit, wrapping with the proportional width
        // still keeps every line inside the card.
        const std::string wide( 200, 'W' );
        const std::string limited = TruncateByCharacters( wide, kMaxCardTextCharacters );
        const auto measure = []( const std::string& candidate ) {
            return static_cast< float >( CountCodePoints( candidate ) ) * 10.0f;
        };
        const std::vector< std::string > lines =
            MobileModLoader::Ui::WrapText( limited, 350.0f, 2, measure );
        CHECK( !lines.empty() );
        CHECK( lines.size() <= 2 );
        for( std::size_t i = 0; i < lines.size(); ++i )
        {
            CHECK( measure( lines[ i ] ) <= 350.0f );
        }

        // The helper returns a new string: stored metadata stays untouched.
        MobileModLoader::ModInfo info;
        info.metadata.author = std::string( 90, 'a' );
        info.metadata.description = std::string( 90, 'd' );
        TruncateByCharacters( info.metadata.author, kMaxCardTextCharacters );
        TruncateByCharacters( info.metadata.description, kMaxCardTextCharacters );
        CHECK_EQ( info.metadata.author.size(), static_cast< std::size_t >( 90 ) );
        CHECK_EQ( info.metadata.description.size(), static_cast< std::size_t >( 90 ) );
    }

    void TestTextLayout()
    {
        using MobileModLoader::Ui::WrapText;
        const std::function< float( const std::string& ) > measure =
            []( const std::string& text ) { return static_cast< float >( text.size() ) * 10.0f; };

        CHECK_EQ( static_cast< unsigned int >(
                      WrapText( "short", 100.0f, 2, measure ).size() ), 1u );

        const std::vector< std::string > two =
            WrapText( "one two three four", 80.0f, 2, measure );
        CHECK_EQ( static_cast< unsigned int >( two.size() ), 2u );
        CHECK_EQ( two[ 0 ], "one two" );
        CHECK_EQ( two[ 1 ], "three..." );

        const std::vector< std::string > longWord =
            WrapText( "abcdefghij klm", 50.0f, 2, measure );
        CHECK_EQ( static_cast< unsigned int >( longWord.size() ), 2u );
        CHECK_EQ( longWord[ 0 ], "abcde" );
        CHECK_EQ( longWord[ 1 ], "fg..." );

        CHECK( WrapText( "", 100.0f, 2, measure ).empty() );
        CHECK( WrapText( "text", 100.0f, 0, measure ).empty() );
    }

    MobileModLoader::ModInfo MakeModInfo( const std::string& archivePath )
    {
        MobileModLoader::ModInfo info;
        info.archivePath = archivePath;
        info.fileName = MobileModLoader::PathUtils::FileName( archivePath );
        info.valid = true;
        info.enabled = true;
        return info;
    }

    void TestMetaTitleAndPathHelpers()
    {
        MobileModLoader::IniFile ini;
        ini.Parse( "[Miscellaneous]\nTitle=My Title\n" );
        MobileModLoader::ModMetadata metadata;
        MobileModLoader::ExtractMetadata( ini, "stem", metadata );
        CHECK_EQ( metadata.name, "My Title" );

        // [Setting] blocks become definitions, with repeated sections and
        // interleaved [SettingCondition] entries preserved in order.
        ini.Parse(
            "[Setting]\n"
            "Name=Style\n"
            "Type=MultipleChoice\n"
            "Option=PC\n"
            "Option=Xbox\n"
            "[SettingCondition]\n"
            "Type=Setting\n"
            "Setting=SwapAB\n"
            "[Setting]\n"
            "Name=SwapAB\n"
            "Type=TickBox\n"
            "Default=1\n"
            "[Miscellaneous]\n"
            "Title=After\n" );
        MobileModLoader::ExtractMetadata( ini, "stem", metadata );
        CHECK_EQ( static_cast< unsigned int >( metadata.settings.size() ), 2u );
        if( metadata.settings.size() == 2u )
        {
            CHECK_EQ( metadata.settings[ 0 ].name, "Style" );
            CHECK_EQ( metadata.settings[ 0 ].type, "MultipleChoice" );
            CHECK_EQ( static_cast< unsigned int >( metadata.settings[ 0 ].options.size() ), 2u );
            CHECK_EQ( metadata.settings[ 0 ].options[ 1 ], "Xbox" );
            CHECK_EQ( metadata.settings[ 1 ].name, "SwapAB" );
            CHECK_EQ( metadata.settings[ 1 ].defaultValue, "1" );
            CHECK( metadata.settings[ 0 ].IsEditable() );
            CHECK( metadata.settings[ 1 ].IsEditable() );
        }

        // Number settings (for example HUD Tweaks' Pixel Offset) keep their
        // bounds and integer flag so the UI can edit and clamp them.
        MobileModLoader::IniFile numberIni;
        numberIni.Parse(
            "[Setting]\n"
            "Group=HUD Element Spacing\n"
            "Name=HUDOffset\n"
            "Title=Pixel Offset\n"
            "Type=Number\n"
            "Integer=1\n"
            "Min=-10000\n"
            "Max=10000\n"
            "Default=100\n" );
        MobileModLoader::ModMetadata numberMetadata;
        MobileModLoader::ExtractMetadata( numberIni, "stem", numberMetadata );
        CHECK_EQ( static_cast< unsigned int >(
                      numberMetadata.settings.size() ), 1u );
        if( numberMetadata.settings.size() == 1u )
        {
            const MobileModLoader::ModSettingDefinition& number =
                numberMetadata.settings[ 0 ];
            CHECK_EQ( number.name, std::string( "HUDOffset" ) );
            CHECK_EQ( number.title, std::string( "Pixel Offset" ) );
            CHECK_EQ( number.type, std::string( "Number" ) );
            CHECK( number.IsEditable() );
            CHECK( number.hasMinimum );
            CHECK( number.hasMaximum );
            CHECK( std::fabs( number.minimumValue - ( -10000.0f ) ) < 0.01f );
            CHECK( std::fabs( number.maximumValue - 10000.0f ) < 0.01f );
            CHECK( number.integerOnly );
            std::string resolved;
            CHECK( number.ResolveDefault( resolved ) );
            CHECK_EQ( resolved, std::string( "100" ) );
        }

        std::string normalized;
        CHECK( MobileModLoader::PathUtils::NormalizeVirtualPath(
            "./CustomFiles//art\\x.p3d", normalized ) );
        CHECK_EQ( normalized, "CustomFiles/art/x.p3d" );
        CHECK( !MobileModLoader::PathUtils::NormalizeVirtualPath(
            "CustomFiles/../evil.p3d", normalized ) );
    }

    void TestModConfiguration()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string path = dir + "/ModSettings.ini";

        MobileModLoader::ModConfiguration configuration;
        CHECK( configuration.Load( path ) ); // missing file is fine
        CHECK( configuration.GetPath() == path );
        CHECK( !configuration.IsDirty() );

        std::string value;
        CHECK( !configuration.GetValue( "a.lmlm", "Style", value ) );

        // Types are carried as text; the Lua bridge converts them.
        CHECK( configuration.SetValue( "a.lmlm", "Style", "2" ) );
        CHECK( configuration.SetValue( "a.lmlm", "SwapAB", "true" ) );
        CHECK( configuration.SetValue( "a.lmlm", "Title", "Hello" ) );
        CHECK( configuration.SetValue( "b.lmlm", "Style", "5" ) );
        CHECK( !configuration.SetValue( "a.lmlm", "Style", "2" ) ); // unchanged
        CHECK( configuration.IsDirty() );

        // Isolation: each mod sees only its own values, case-insensitively.
        CHECK( configuration.GetValue( "A.LMLM", "style", value ) );
        CHECK_EQ( value, std::string( "2" ) );
        CHECK( configuration.GetValue( "b.lmlm", "Style", value ) );
        CHECK_EQ( value, std::string( "5" ) );
        CHECK( !configuration.GetValue( "b.lmlm", "SwapAB", value ) );

        std::vector< std::pair< std::string, std::string > > values;
        configuration.GetValues( "a.lmlm", values );
        CHECK_EQ( static_cast< unsigned int >( values.size() ), 3u );

        // Persistence: a new store reads exactly the same values.
        CHECK( configuration.Save() );
        CHECK( !configuration.IsDirty() );
        MobileModLoader::ModConfiguration reloaded;
        CHECK( reloaded.Load( path ) );
        CHECK( reloaded.GetValue( "a.lmlm", "SwapAB", value ) );
        CHECK_EQ( value, std::string( "true" ) );
        CHECK( reloaded.GetValue( "b.lmlm", "Style", value ) );
        CHECK_EQ( value, std::string( "5" ) );

        // Removal is persisted too.
        CHECK( configuration.RemoveValue( "b.lmlm", "Style" ) );
        CHECK( !configuration.RemoveValue( "b.lmlm", "Style" ) );
        CHECK( configuration.Save() );
        MobileModLoader::ModConfiguration removed;
        CHECK( removed.Load( path ) );
        CHECK( !removed.GetValue( "b.lmlm", "Style", value ) );

        // A missing file is an empty store, but saving into a directory that
        // does not exist fails without touching anything.
        MobileModLoader::ModConfiguration broken;
        CHECK( broken.Load( dir + "/missing/ModSettings.ini" ) );
        CHECK( broken.SetValue( "a.lmlm", "X", "1" ) );
        CHECK( !broken.Save() );

        RemoveTree( dir );
    }

    void TestModSettingDefaults()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Configurable\n"
            "[Setting]\n"
            "Name=Style\n"
            "Type=MultipleChoice\n"
            "Option=PC\n"
            "Option=Xbox\n"
            "[Setting]\n"
            "Name=SwapAB\n"
            "Type=TickBox\n"
            "[Setting]\n"
            "Name=UnsupportedCheck\n"
            "Type=TickBox\n"
            "Default=1\n"
            "[Setting]\n"
            "Name=Disclaimer\n"
            "Type=Label\n" } );
        CHECK( writer.Write( dir + "/cfg.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "cfg.lmlm", true ) );

        MobileModLoader::ModConfiguration configuration;
        CHECK( configuration.Load( dir + "/ModSettings.ini" ) );

        MobileModLoader::Lua::MmlLuaModContext context( "cfg.lmlm", std::string(),
                                                        &configuration );
        std::string value;
        // No stored value: Meta.ini defaults, matching the FCM scripts.
        CHECK( context.GetSetting( "Style", value ) );
        CHECK_EQ( value, std::string( "0" ) );
        CHECK( context.GetSetting( "SwapAB", value ) );
        CHECK_EQ( value, std::string( "false" ) );
        CHECK( context.GetSetting( "UnsupportedCheck", value ) );
        CHECK_EQ( value, std::string( "true" ) );
        // Labels have no value; unknown keys are nil.
        CHECK( !context.GetSetting( "Disclaimer", value ) );
        CHECK( !context.GetSetting( "Missing", value ) );

        // A stored value replaces the default.
        CHECK( configuration.SetValue( "cfg.lmlm", "Style", "1" ) );
        CHECK( context.GetSetting( "Style", value ) );
        CHECK_EQ( value, std::string( "1" ) );

        std::vector< std::pair< std::string, std::string > > values;
        context.GetSettings( values );
        bool hasStyle = false;
        bool hasSwap = false;
        for( std::size_t i = 0; i < values.size(); ++i )
        {
            if( values[ i ].first == "Style" )
            {
                hasStyle = values[ i ].second == "1";
            }
            if( values[ i ].first == "SwapAB" )
            {
                hasSwap = values[ i ].second == "false";
            }
        }
        CHECK( hasStyle );
        CHECK( hasSwap );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestModContentAndVfs()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        // Mod A: two CustomFiles, one AdditionalFiles.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Mod A\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "AAAA" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/a.con", "A2" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/rewards.mfk", "x" } );
        CHECK( writer.Write( dir + "/a_mod.lmlm", files ) );

        // Mod B: shares one path, adds another, has a Lua PathHandler.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Mod B\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "BBBBBB" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/only_b.p3d", "B2" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathHandlers]\n"
            "art\\handled.p3d=Resources/handlers/handled.lua\n"
            "..\\evil.p3d=Resources/handlers/evil.lua\n" } );
        CHECK( writer.Write( dir + "/b_mod.lmlm", files ) );

        // Mod C: unsafe path, duplicate path, and a valid one.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Mod C\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/ok.p3d", "ok" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/dup.p3d", "first" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/dup.p3d", "second" } );
        files.push_back( ArchiveFile{ "CustomFiles/../evil.p3d", "evil" } );
        CHECK( writer.Write( dir + "/c_mod.lmlm", files ) );

        MobileModLoader::ModContent contentA;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/a_mod.lmlm" ), contentA, error ) );
        CHECK_EQ( static_cast< unsigned int >( contentA.files.size() ), 3u );
        CHECK_EQ( static_cast< unsigned int >( contentA.additionalFiles ), 1u );
        CHECK( contentA.warnings.empty() );

        MobileModLoader::ModContent contentB;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/b_mod.lmlm" ), contentB, error ) );
        CHECK_EQ( static_cast< unsigned int >( contentB.files.size() ), 2u );
        CHECK( contentB.hasCustomFilesIni );
        CHECK_EQ( static_cast< unsigned int >( contentB.pathHandlers.size() ), 1u );
        CHECK_EQ( contentB.pathHandlers[ 0 ].normalizedPath, "art/handled.p3d" );
        CHECK( contentB.warnings.size() >= 1u ); // unsafe handler path ignored

        MobileModLoader::ModContent contentC;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/c_mod.lmlm" ), contentC, error ) );
        CHECK_EQ( static_cast< unsigned int >( contentC.files.size() ), 2u );
        CHECK( !contentC.warnings.empty() );

        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( contentA, 0 );
        vfs.Mount( contentB, 1 );
        CHECK_EQ( static_cast< unsigned int >( vfs.GetFileCount() ), 4u );
        CHECK_EQ( static_cast< unsigned int >( vfs.GetConflictCount() ), 1u );

        MobileModLoader::VfsFile resolved;
        CHECK( vfs.Resolve( "ART/SHARED.P3D", resolved ) );
        CHECK_EQ( resolved.modFileName, "b_mod.lmlm" );
        CHECK_EQ( resolved.priority, 1 );
        CHECK_EQ( resolved.size, static_cast< unsigned long long >( 6 ) );

        CHECK( vfs.Resolve( "scripts\\a.con", resolved ) );
        CHECK_EQ( resolved.modFileName, "a_mod.lmlm" );

        CHECK_EQ( vfs.GetConflicts()[ 0 ].candidates.size(), static_cast< std::size_t >( 2 ) );
        CHECK_EQ( vfs.GetConflicts()[ 0 ].candidates[ 0 ].modFileName, "b_mod.lmlm" );

        CHECK( vfs.Unmount( "b_mod.lmlm" ) );
        CHECK_EQ( static_cast< unsigned int >( vfs.GetConflictCount() ), 0u );
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, "a_mod.lmlm" );

        vfs.Mount( contentB, 5 );
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.priority, 5 );
        CHECK_EQ( resolved.archiveEntryPath, "CustomFiles/art/shared.p3d" );

        // Remounting replaces the previous priority of the same mod.
        vfs.Mount( contentB, 2 );
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.priority, 2 );

        CHECK( !vfs.Unmount( "does-not-exist.lmlm" ) );
        CHECK( !vfs.Resolve( "../escape.p3d", resolved ) );

        // Equal priorities are deterministic (mod file name, ascending).
        vfs.Mount( contentA, 10 );
        vfs.Mount( contentB, 10 );
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, "a_mod.lmlm" );

        RemoveTree( dir );
    }

    void TestDigestCacheAfterRescan()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Cache\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/cache.p3d", "first" } );
        CHECK( writer.Write( dir + "/cache_mod.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "cache_mod.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        const std::string firstDigest =
            registry.GetPublishedInputs().archives[ 0 ].sha256;
        CHECK( !firstDigest.empty() );

        // A rescan is an explicit rehash, but with unchanged content the
        // published inputs must adopt the new scan generation. Otherwise the
        // next activation clears the digest cache and hashes everything again.
        CHECK( manager.Refresh() );
        CHECK( manager.GetScanGeneration() !=
               registry.GetPublishedInputs().scanGeneration );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Unchanged );
        CHECK_EQ( registry.GetPublishedInputs().scanGeneration,
                  manager.GetScanGeneration() );

        // A second call after the rescan must not invalidate anything.
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Unchanged );
        CHECK_EQ( registry.GetPublishedInputs().scanGeneration,
                  manager.GetScanGeneration() );

        // Real content changes are still detected after a rescan.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Cache\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/cache.p3d", "second version" } );
        CHECK( writer.Write( dir + "/cache_mod.lmlm", files ) );
        CHECK( manager.Refresh() );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( registry.GetPublishedInputs().archives[ 0 ].sha256 != firstDigest );

        MobileModLoader::VfsFileHandle handle;
        std::string error;
        CHECK( MobileModLoader::VfsSnapshot::Open( registry.GetSnapshot(),
                                                   "art/cache.p3d", handle, error ) );
        std::vector< unsigned char > data;
        CHECK( handle.Read( data, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ), "second version" );

        RemoveTree( dir );
    }

    void TestDigestCachePersistenceAndAutomaticScan()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=PersistCache\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/persist.p3d", "content" } );
        CHECK( writer.Write( dir + "/persist.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.RefreshAutomatic() );
        CHECK( !manager.GetScanForcesRehash() );
        CHECK( manager.SetModEnabled( "persist.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        registry.ClearDigestCache();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        const std::string firstDigest =
            registry.GetPublishedInputs().archives[ 0 ].sha256;
        CHECK_EQ( firstDigest.size(), static_cast< std::size_t >( 64 ) );

        const std::string cachePath = dir + "/ModDigestCache.txt";
        CHECK( FileExists( cachePath ) );
        std::string cacheText;
        {
            std::ifstream input( cachePath.c_str(), std::ios::in | std::ios::binary );
            cacheText.assign( std::istreambuf_iterator< char >( input ),
                              std::istreambuf_iterator< char >() );
        }
        CHECK( cacheText.find( firstDigest ) != std::string::npos );

        // Simulate a cold process: clear only the RAM cache, poison the
        // persisted digest, and run an automatic scan. It must reuse the
        // persisted entry (the fake digest) instead of hashing the archive.
        const std::string fakeDigest( 64, '0' );
        const std::size_t position = cacheText.find( firstDigest );
        CHECK( position != std::string::npos );
        if( position != std::string::npos )
        {
            cacheText.replace( position, firstDigest.size(), fakeDigest );
        }
        CHECK( WriteFile( cachePath, cacheText ) );
        registry.ClearDigestCache();
        CHECK( manager.RefreshAutomatic() );
        CHECK( !manager.GetScanForcesRehash() );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK_EQ( registry.GetPublishedInputs().archives[ 0 ].sha256,
                  fakeDigest );

        // Explicit "Actualizar" forces a real rehash and repairs the cache.
        CHECK( manager.Refresh() );
        CHECK( manager.GetScanForcesRehash() );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK_EQ( registry.GetPublishedInputs().archives[ 0 ].sha256,
                  firstDigest );
        CHECK( FileExists( cachePath ) );
        std::string repaired;
        {
            std::ifstream input( cachePath.c_str(), std::ios::in | std::ios::binary );
            repaired.assign( std::istreambuf_iterator< char >( input ),
                             std::istreambuf_iterator< char >() );
        }
        CHECK( repaired.find( firstDigest ) != std::string::npos );

        // A second explicit scan with unchanged content is Unchanged.
        CHECK( manager.Refresh() );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Unchanged );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    bool WaitForRefresh( unsigned long long generation,
                         MobileModLoader::RefreshResult& result )
    {
        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        for( int i = 0; i < 30000; ++i )
        {
            if( registry.PollRefresh( generation, result ) )
            {
                return true;
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
        }
        return false;
    }

    void TestAsyncActivation()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        // A heavy mod gives a measurable build window; b is small.
        std::string heavy;
        heavy.reserve( 16u * 1024u * 1024u );
        for( int i = 0; i < 16 * 1024 * 1024; ++i )
        {
            heavy.push_back( static_cast< char >( ( i * 31 + 7 ) & 0xFF ) );
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Heavy\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/heavy.p3d", heavy } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "heavy" } );
        CHECK( writer.Write( dir + "/heavy.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Small B\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/b.p3d", "B" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "B" } );
        CHECK( writer.Write( dir + "/b.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "heavy.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        registry.WaitForIdle();

        // BeginRefresh must return immediately: the 16 MB hash runs in the
        // worker, not in the caller (the SDL UI thread in the real app).
        const std::chrono::steady_clock::time_point start =
            std::chrono::steady_clock::now();
        unsigned long long generation = registry.BeginRefresh( manager );
        const double startMs = std::chrono::duration< double, std::milli >(
            std::chrono::steady_clock::now() - start ).count();
        CHECK( generation != 0 );
        CHECK( startMs < 150.0 );

        // Polling while the worker is busy must not block.
        MobileModLoader::RefreshResult result = MobileModLoader::RefreshResult::Stale;
        const std::chrono::steady_clock::time_point pollStart =
            std::chrono::steady_clock::now();
        registry.PollRefresh( generation, result );
        const double pollMs = std::chrono::duration< double, std::milli >(
            std::chrono::steady_clock::now() - pollStart ).count();
        CHECK( pollMs < 50.0 );

        CHECK( WaitForRefresh( generation, result ) );
        CHECK( result == MobileModLoader::RefreshResult::Published ||
               result == MobileModLoader::RefreshResult::Unchanged );

        MobileModLoader::VfsFile file;
        CHECK( registry.GetSnapshot()->Resolve( "art/heavy.p3d", file ) );
        CHECK_EQ( file.size, static_cast< unsigned long long >( heavy.size() ) );

        // Activating a second mod rebuilds in the background.
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        generation = registry.BeginRefresh( manager );
        CHECK( WaitForRefresh( generation, result ) );
        CHECK( result == MobileModLoader::RefreshResult::Published ||
               result == MobileModLoader::RefreshResult::Unchanged );
        CHECK( registry.GetSnapshot()->Resolve( "art/b.p3d", file ) );

        // Rescan without content changes: the generation is adopted.
        CHECK( manager.Refresh() );
        generation = registry.BeginRefresh( manager );
        CHECK( WaitForRefresh( generation, result ) );
        CHECK( result == MobileModLoader::RefreshResult::Unchanged );
        CHECK_EQ( registry.GetPublishedInputs().scanGeneration,
                  manager.GetScanGeneration() );

        // Change the LoadOrder while a heavy build runs: the first
        // generation must be discarded and never published.
        CHECK( manager.SetLoadOrder( { "heavy.lmlm", "b.lmlm" } ) );
        const unsigned long long staleGeneration = registry.BeginRefresh( manager );
        CHECK( manager.SetLoadOrder( { "b.lmlm", "heavy.lmlm" } ) );
        const unsigned long long latestGeneration = registry.BeginRefresh( manager );

        MobileModLoader::RefreshResult staleResult =
            MobileModLoader::RefreshResult::Published;
        CHECK( WaitForRefresh( staleGeneration, staleResult ) );
        CHECK( staleResult == MobileModLoader::RefreshResult::Stale );

        MobileModLoader::RefreshResult latestResult =
            MobileModLoader::RefreshResult::Stale;
        CHECK( WaitForRefresh( latestGeneration, latestResult ) );
        CHECK( latestResult == MobileModLoader::RefreshResult::Published ||
               latestResult == MobileModLoader::RefreshResult::Unchanged );

        const std::vector< std::string > published =
            registry.GetPublishedInputs().orderedEnabledMods;
        CHECK_EQ( static_cast< unsigned int >( published.size() ), 2u );
        CHECK_EQ( published[ 0 ], std::string( "b.lmlm" ) );
        CHECK_EQ( published[ 1 ], std::string( "heavy.lmlm" ) );
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.p3d", file ) );
        CHECK_EQ( file.modFileName, "heavy.lmlm" );

        // Rapid toggles: only the newest state matters and the final
        // snapshot matches it.
        unsigned long long lastGeneration = 0;
        for( int i = 0; i < 8; ++i )
        {
            CHECK( manager.SetModEnabled( "b.lmlm", ( i % 2 ) == 0 ) );
            lastGeneration = registry.BeginRefresh( manager );
        }
        MobileModLoader::RefreshResult lastResult =
            MobileModLoader::RefreshResult::Stale;
        CHECK( WaitForRefresh( lastGeneration, lastResult ) );
        CHECK( lastResult == MobileModLoader::RefreshResult::Published ||
               lastResult == MobileModLoader::RefreshResult::Unchanged );
        CHECK_EQ( static_cast< unsigned int >(
                      registry.GetPublishedInputs().orderedEnabledMods.size() ), 1u );

        // An open handle keeps the old snapshot alive across a rebuild.
        MobileModLoader::VfsFileHandle handle;
        std::string error;
        CHECK( MobileModLoader::VfsSnapshot::Open( registry.GetSnapshot(),
                                                   "art/heavy.p3d", handle, error ) );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        generation = registry.BeginRefresh( manager );
        CHECK( WaitForRefresh( generation, result ) );
        unsigned char buffer[ 16 ];
        CHECK( handle.ReadRange( 0, buffer, sizeof( buffer ), error ) );
        CHECK( std::memcmp( buffer, heavy.data(), sizeof( buffer ) ) == 0 );

        // A failed build keeps the previous snapshot published.
        const std::shared_ptr< const MobileModLoader::VfsSnapshot > beforeFailure =
            registry.GetSnapshot();
        CHECK( WriteFile( dir + "/heavy.lmlm", "corrupt archive" ) );
        generation = registry.BeginRefresh( manager );
        CHECK( WaitForRefresh( generation, result ) );
        CHECK( result == MobileModLoader::RefreshResult::BuildFailed );
        CHECK( registry.GetSnapshot().get() == beforeFailure.get() );
        CHECK( !registry.GetLastBuildError().empty() );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestUtf8()
    {
        using MobileModLoader::Ui::DecodeUtf8;

        const std::string utf8 = "A\xC3\xA1\xC3\xB1\xC2\xB7\xE2\x80\xA6";
        unsigned int codepoint = 0;
        std::size_t position = DecodeUtf8( utf8, 0, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 'A' ) );
        position = DecodeUtf8( utf8, position, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0xE1 ) );
        position = DecodeUtf8( utf8, position, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0xF1 ) );
        position = DecodeUtf8( utf8, position, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0xB7 ) );
        position = DecodeUtf8( utf8, position, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0x2026 ) );
        CHECK_EQ( position, utf8.size() );

        position = DecodeUtf8( "\xFF", 0, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0xFFFD ) );
        CHECK_EQ( position, static_cast< std::size_t >( 1 ) );

        // A truncated sequence is invalid and advances one byte.
        position = DecodeUtf8( "\xC3", 0, codepoint );
        CHECK_EQ( codepoint, static_cast< unsigned int>( 0xFFFD ) );
        CHECK_EQ( position, static_cast< std::size_t >( 1 ) );
    }

    void TestMultiRootVfs()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Roots\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "CUSTOM" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/art/shared.p3d", "ADDITIONAL" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/art/extra.p3d", "EXTRA" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/missions/rewards.mfk",
                                     "BindReward( ... );" } );
        files.push_back( ArchiveFile{ "CustomText/spanish.txt", "text" } );
        files.push_back( ArchiveFile{ "Resources/lib/helper.lua", "lua" } );
        CHECK( writer.Write( dir + "/roots.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/roots.lmlm" ), content, error ) );

        CHECK_EQ( content.additionalFiles, 3u );
        CHECK_EQ( content.blockedFiles, 0u );
        CHECK_EQ( static_cast< unsigned int >( content.customTextFiles.size() ), 1u );
        CHECK_EQ( content.resourceFiles, 1u );
        CHECK_EQ( static_cast< unsigned int >( content.files.size() ), 4u );

        int sharedCandidates = 0;
        for( std::size_t i = 0; i < content.files.size(); ++i )
        {
            const MobileModLoader::ModFileEntry& entry = content.files[ i ];
            if( entry.normalizedKey == "art/shared.p3d" )
            {
                ++sharedCandidates;
                if( entry.sourceRoot == MobileModLoader::ModSourceRoot::CustomFiles )
                {
                    CHECK_EQ( entry.sourceRank, 0 );
                    CHECK_EQ( entry.archiveEntryPath,
                              std::string( "CustomFiles/art/shared.p3d" ) );
                }
                else
                {
                    CHECK_EQ( entry.sourceRank, 1 );
                    CHECK_EQ( entry.archiveEntryPath,
                              std::string( "AdditionalFiles/art/shared.p3d" ) );
                }
            }
        }
        CHECK_EQ( sharedCandidates, 2 );

        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        MobileModLoader::VfsFile resolved;
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK( resolved.sourceRoot == MobileModLoader::ModSourceRoot::CustomFiles );
        CHECK_EQ( resolved.archiveEntryPath,
                  std::string( "CustomFiles/art/shared.p3d" ) );
        CHECK( vfs.Resolve( "art/extra.p3d", resolved ) );
        CHECK( resolved.sourceRoot == MobileModLoader::ModSourceRoot::AdditionalFiles );
        CHECK( vfs.Resolve( "scripts/missions/rewards.mfk", resolved ) );
        CHECK_EQ( resolved.sourceRoot,
                  MobileModLoader::ModSourceRoot::AdditionalFiles );

        // A higher-priority mod wins across roots.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=High\n" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/art/shared.p3d", "HIGH" } );
        CHECK( writer.Write( dir + "/high.lmlm", files ) );
        MobileModLoader::ModContent highContent;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/high.lmlm" ), highContent, error ) );
        vfs.Mount( highContent, 1 );
        CHECK( vfs.Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, std::string( "high.lmlm" ) );

        // Same priority: the result is deterministic regardless of mount order.
        MobileModLoader::VirtualFileSystem firstOrder;
        firstOrder.Mount( content, 5 );
        firstOrder.Mount( highContent, 5 );
        MobileModLoader::VirtualFileSystem secondOrder;
        secondOrder.Mount( highContent, 5 );
        secondOrder.Mount( content, 5 );
        MobileModLoader::VfsFile a;
        MobileModLoader::VfsFile b;
        CHECK( firstOrder.Resolve( "art/shared.p3d", a ) );
        CHECK( secondOrder.Resolve( "art/shared.p3d", b ) );
        CHECK_EQ( a.modFileName, b.modFileName );

        // The snapshot can read an AdditionalFiles entry.
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );
        MobileModLoader::VfsFileHandle handle;
        CHECK( MobileModLoader::VfsSnapshot::Open( snapshot, "art/extra.p3d",
                                                   handle, error ) );
        unsigned char buffer[ 5 ];
        CHECK( handle.ReadRange( 0, buffer, sizeof( buffer ), error ) );
        CHECK( std::memcmp( buffer, "EXTRA", sizeof( buffer ) ) == 0 );

        // LoadOrder decides priority through the registry.
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "high.lmlm", true ) );
        CHECK( manager.SetModEnabled( "roots.lmlm", true ) );
        CHECK( manager.SetLoadOrder( { "roots.lmlm", "high.lmlm" } ) );
        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        MobileModLoader::RefreshResult result = registry.RefreshIfNeeded( manager );
        CHECK( result == MobileModLoader::RefreshResult::Published ||
               result == MobileModLoader::RefreshResult::Unchanged );
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, std::string( "high.lmlm" ) );

        CHECK( manager.SetLoadOrder( { "high.lmlm", "roots.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, std::string( "roots.lmlm" ) );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestCapabilities()
    {
        const MobileModLoader::CapabilityRegistry& capabilities =
            MobileModLoader::CapabilityRegistry::GetInstance();

        CHECK( capabilities.GetHackStatus( "CustomFiles" ) ==
               MobileModLoader::CapabilityStatus::Supported );
        CHECK( capabilities.GetHackStatus( "customfiles" ) ==
               MobileModLoader::CapabilityStatus::Supported );
        CHECK( capabilities.GetHackStatus( "CustomLimits" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomText" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomHeadlights" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "FileSystemRCFs" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomLicenseScreenTime" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomTrafficSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomAudioSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomInteriorSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomTriggerActions" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "RoadNames" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "AdditionalScriptFunctionality" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "DynamicTreeNodeEntityLimits" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "LensFlare" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "hacksupport" ) ==
               MobileModLoader::CapabilityStatus::Supported );
        CHECK( capabilities.GetHackStatus( "LuaSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "IncreasedRewardLimits" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomCharacterSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "OverrideShaderParameters" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "VideoTextureSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "OggVorbisSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "CustomAudioFormatSupport" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetHackStatus( "RestoreWaspDestroyDialog" ) ==
               MobileModLoader::CapabilityStatus::Partial );
        CHECK( capabilities.GetRequiredModStatus( "Direct3D9" ) ==
               MobileModLoader::CapabilityStatus::NotApplicable );
        CHECK( capabilities.IsRewardContentAvailable() );

        MobileModLoader::ModDependency self;
        self.fileName = "self.lmlm";
        self.enabled = true;
        self.usable = true;
        std::vector< MobileModLoader::ModDependency > installed( 1, self );

        MobileModLoader::ModCapabilities declared;
        std::string reason;
        CHECK( capabilities.Evaluate( declared, self, installed, reason ) ==
               MobileModLoader::ModCompatibility::Compatible );

        declared.requiredHacks.push_back( "CustomFiles" );
        CHECK( capabilities.Evaluate( declared, self, installed, reason ) ==
               MobileModLoader::ModCompatibility::Compatible );

        declared.requiredHacks.push_back( "CustomText" );
        CHECK( capabilities.Evaluate( declared, self, installed, reason ) ==
               MobileModLoader::ModCompatibility::Partial );
        CHECK( reason.find( "CustomText" ) != std::string::npos );

        MobileModLoader::ModCapabilities rendererOnly;
        rendererOnly.requiredMods.push_back( "Direct3D9" );
        // Not applicable on Android: it is explained but does not block.
        CHECK( capabilities.Evaluate( rendererOnly, self, installed, reason ) ==
               MobileModLoader::ModCompatibility::Compatible );

        // Dependency states: absent, installed+disabled, enabled+compatible,
        // enabled+incompatible and installed but unusable.
        MobileModLoader::ModDependency disabledMod;
        disabledMod.fileName = "disabled.lmlm";
        disabledMod.internalName = "DisabledMod";
        disabledMod.enabled = false;
        disabledMod.usable = true;

        MobileModLoader::ModDependency enabledMod;
        enabledMod.fileName = "enabled.lmlm";
        enabledMod.internalName = "EnabledMod";
        enabledMod.enabled = true;
        enabledMod.usable = true;

        MobileModLoader::ModDependency incompatibleMod;
        incompatibleMod.fileName = "incompatible.lmlm";
        incompatibleMod.enabled = true;
        incompatibleMod.usable = true;
        incompatibleMod.compatible = false;

        MobileModLoader::ModDependency brokenMod;
        brokenMod.fileName = "broken.lmlm";
        brokenMod.enabled = true;
        brokenMod.usable = false;

        std::vector< MobileModLoader::ModDependency > dependencies;
        dependencies.push_back( disabledMod );
        dependencies.push_back( enabledMod );
        dependencies.push_back( incompatibleMod );
        dependencies.push_back( brokenMod );

        std::string display;
        CHECK( capabilities.GetDependencyStatus( "disabled", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Disabled );
        CHECK_EQ( display, std::string( "disabled.lmlm" ) );
        CHECK( capabilities.GetDependencyStatus( "EnabledMod", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Satisfied );
        CHECK( capabilities.GetDependencyStatus( "incompatible", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Incompatible );
        CHECK( capabilities.GetDependencyStatus( "broken", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Incompatible );
        CHECK( capabilities.GetDependencyStatus( "Direct3D9", dependencies, display ) ==
               MobileModLoader::DependencyStatus::NotApplicable );
        CHECK( capabilities.GetDependencyStatus( "CustomFiles", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Satisfied );

        // RequiredMod=LensFlare resolves to the enabled built-in hack/mod.
        CHECK( capabilities.GetDependencyStatus( "LensFlare", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Satisfied );
        CHECK( capabilities.GetDependencyStatus( "lensflare", dependencies, display ) ==
               MobileModLoader::DependencyStatus::Satisfied );

        MobileModLoader::ModCapabilities requiresDisabled;
        requiresDisabled.requiredMods.push_back( "disabled" );
        CHECK( capabilities.Evaluate( requiresDisabled, self, dependencies, reason ) ==
               MobileModLoader::ModCompatibility::Partial );
        CHECK( reason.find( "deshabilitada" ) != std::string::npos );

        MobileModLoader::ModCapabilities requiresEnabled;
        requiresEnabled.requiredMods.push_back( "enabled" );
        CHECK( capabilities.Evaluate( requiresEnabled, self, dependencies, reason ) ==
               MobileModLoader::ModCompatibility::Compatible );

        MobileModLoader::ModCapabilities requiresIncompatible;
        requiresIncompatible.requiredMods.push_back( "incompatible" );
        CHECK( capabilities.Evaluate( requiresIncompatible, self, dependencies, reason ) ==
               MobileModLoader::ModCompatibility::Partial );
        CHECK( reason.find( "incompatible" ) != std::string::npos );

        // Conflicts: unilateral, reciprocal and inactive while disabled.
        MobileModLoader::ModDependency other;
        other.fileName = "other.lmlm";
        other.internalName = "OtherMod";
        other.enabled = true;
        other.usable = true;
        std::vector< MobileModLoader::ModDependency > twoMods;
        twoMods.push_back( self );
        twoMods.push_back( other );

        MobileModLoader::ModCapabilities declaresConflict;
        declaresConflict.conflictingMods.push_back( "other" );
        CHECK( capabilities.Evaluate( declaresConflict, self, twoMods, reason ) ==
               MobileModLoader::ModCompatibility::Partial );
        CHECK( reason.find( "conflictos" ) != std::string::npos );

        // Reciprocal: only the other mod declares the conflict.
        twoMods[ 1 ].declaredConflicts.push_back( "self" );
        MobileModLoader::ModCapabilities noDeclarations;
        CHECK( capabilities.Evaluate( noDeclarations, self, twoMods, reason ) ==
               MobileModLoader::ModCompatibility::Partial );

        // A disabled mod cannot conflict.
        twoMods[ 1 ].enabled = false;
        CHECK( capabilities.Evaluate( noDeclarations, self, twoMods, reason ) ==
               MobileModLoader::ModCompatibility::Compatible );

        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=Needs Text\n"
            "RequiredHack=CustomFiles\n"
            "RequiredHack=CustomText\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     "BindReward( ... );" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathHandlers]\n"
            "art\\handled.p3d=Resources/handled.lua\n" } );
        CHECK( writer.Write( dir + "/needs_text.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Plain\n" } );
        CHECK( writer.Write( dir + "/plain.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );

        bool foundNeedsText = false;
        bool foundPlain = false;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            const MobileModLoader::ModInfo& info = manager.GetMods()[ i ];
            if( info.fileName == "needs_text.lmlm" )
            {
                foundNeedsText = true;
                CHECK( info.capabilities.compatibility ==
                       MobileModLoader::ModCompatibility::Partial );
                // The reward gate is open now; the remaining blocking reason
                // is the Partial LuaSupport dependency.
                CHECK( info.capabilities.compatibilityReason.find(
                           "recompensas bloqueadas" ) == std::string::npos );
                // Lua path handlers run through LuaSupport (Partial).
                CHECK( info.capabilities.compatibilityReason.find(
                           "LuaSupport" ) != std::string::npos );
                CHECK_EQ( static_cast< unsigned int >(
                              info.capabilities.requiredHacks.size() ), 3u );
            }
            if( info.fileName == "plain.lmlm" )
            {
                foundPlain = true;
                CHECK( info.capabilities.compatibility ==
                       MobileModLoader::ModCompatibility::Compatible );
                CHECK( info.capabilities.compatibilityReason.empty() );
            }
        }
        CHECK( foundNeedsText );
        CHECK( foundPlain );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestHackNumericOptions()
    {
        using MobileModLoader::HackSettings::FormatFloat;
        using MobileModLoader::HackSettings::ParseFloat;
        using MobileModLoader::Ui::HackOptionDefinition;
        using MobileModLoader::Ui::HackOptionType;

        // Direct numeric editing uses strict parsing followed by clamping.
        float value = 0.0f;
        CHECK( ParseFloat( "0", 0.01f, 20.0f, value ) );
        CHECK( std::fabs( value - 0.01f ) < 0.0001f );
        CHECK( ParseFloat( "999", 0.01f, 20.0f, value ) );
        CHECK( std::fabs( value - 20.0f ) < 0.0001f );
        CHECK( ParseFloat( "8", 0.01f, 20.0f, value ) );
        CHECK( std::fabs( value - 8.0f ) < 0.0001f );
        CHECK( ParseFloat( ".5", 0.01f, 20.0f, value ) );
        CHECK( std::fabs( value - 0.5f ) < 0.0001f );
        CHECK( !ParseFloat( "", 0.01f, 20.0f, value ) );
        CHECK( !ParseFloat( "abc", 0.01f, 20.0f, value ) );
        CHECK( !ParseFloat( "1.5x", 0.01f, 20.0f, value ) );
        CHECK( !ParseFloat( "nan", 0.01f, 20.0f, value ) );

        CHECK_EQ( FormatFloat( 0.19f ), std::string( "0.19" ) );
        CHECK_EQ( FormatFloat( 0.5f ), std::string( "0.5" ) );
        CHECK_EQ( FormatFloat( 8.0f ), std::string( "8" ) );
        CHECK_EQ( FormatFloat( 20.0f ), std::string( "20" ) );
        CHECK_EQ( FormatFloat( 2.3f ), std::string( "2.3" ) );

        const std::vector< HackOptionDefinition > options =
            MobileModLoader::Ui::GetHackOptionDefinitions(
                ModHackIds::OrbitCamera );
        CHECK_EQ( static_cast< unsigned int >( options.size() ), 11u );
        bool sawX = false;
        bool sawY = false;
        bool sawZ = false;
        bool sawGamepadY = false;
        bool sawResetMode = false;
        for( std::size_t i = 0; i < options.size(); ++i )
        {
            const HackOptionDefinition& option = options[ i ];
            if( option.key == "SensitivityX" )
            {
                sawX = true;
                CHECK( option.type == HackOptionType::Number );
                CHECK_EQ( option.defaultValue, std::string( "0.19" ) );
                CHECK( std::fabs( option.minimumValue - 0.01f ) < 0.0001f );
                CHECK( std::fabs( option.maximumValue - 20.0f ) < 0.0001f );
            }
            else if( option.key == "SensitivityY" )
            {
                sawY = true;
                CHECK( option.type == HackOptionType::Number );
                CHECK_EQ( option.defaultValue, std::string( "0.19" ) );
                CHECK( std::fabs( option.minimumValue - 0.01f ) < 0.0001f );
                CHECK( std::fabs( option.maximumValue - 20.0f ) < 0.0001f );
            }
            else if( option.key == "SensitivityZ" )
            {
                sawZ = true;
                CHECK( option.type == HackOptionType::Number );
                CHECK_EQ( option.defaultValue, std::string( "0.5" ) );
                CHECK( std::fabs( option.minimumValue - 0.01f ) < 0.0001f );
                CHECK( std::fabs( option.maximumValue - 20.0f ) < 0.0001f );
            }
            else if( option.key == "GamepadSensitivityY" )
            {
                sawGamepadY = true;
                CHECK( option.type == HackOptionType::Number );
                CHECK_EQ( option.defaultValue, std::string( "2.3" ) );
                CHECK( std::fabs( option.minimumValue - 0.1f ) < 0.0001f );
                CHECK( std::fabs( option.maximumValue - 20.0f ) < 0.0001f );
            }
            else if( option.key == "RestRotXMode" )
            {
                sawResetMode = true;
                CHECK( option.type == HackOptionType::Choice );
            }
        }
        CHECK( sawX );
        CHECK( sawY );
        CHECK( sawZ );
        CHECK( sawGamepadY );
        CHECK( sawResetMode );
    }

    void TestAspectRatioOptions()
    {
        using MobileModLoader::Ui::HackOptionDefinition;
        using MobileModLoader::Ui::HackOptionType;

        const std::vector< HackOptionDefinition > aspectOptions =
            MobileModLoader::Ui::GetHackOptionDefinitions(
                ModHackIds::AspectRatioSupport );
        CHECK_EQ( static_cast< unsigned int >( aspectOptions.size() ), 12u );
        CHECK( MobileModLoader::Ui::HackHasOptions(
            ModHackIds::AspectRatioSupport ) );
        CHECK( aspectOptions.size() >= 3u );
        if( aspectOptions.size() >= 3u )
        {
            // The radar corner option sits directly below AspectRatio.
            CHECK_EQ( aspectOptions[ 0 ].key,
                      std::string( "AutomaticAspectRatio" ) );
            CHECK_EQ( aspectOptions[ 1 ].key, std::string( "AspectRatio" ) );
            CHECK_EQ( aspectOptions[ 2 ].key,
                      std::string( "HUDMapPosition" ) );
        }
        bool sawAutomatic = false;
        bool sawAspect = false;
        bool sawHudMapPosition = false;
        bool sawWorld = false;
        bool sawFovMode = false;
        bool sawFov = false;
        bool sawBonusGame = false;
        bool sawHud = false;
        bool sawMenus = false;
        bool sawCursor = false;
        bool sawMovies = false;
        bool sawMovieColour = false;
        for( std::size_t i = 0; i < aspectOptions.size(); ++i )
        {
            const HackOptionDefinition& option = aspectOptions[ i ];
            if( option.key == "AutomaticAspectRatio" )
            {
                sawAutomatic = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "AspectRatio" )
            {
                sawAspect = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "16:9" ) );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionValues.size() ), 7u );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionLabels.size() ), 7u );
                bool saw20By9 = false;
                for( std::size_t j = 0; j < option.optionValues.size(); ++j )
                {
                    if( option.optionValues[ j ] == "20:9" &&
                        option.optionLabels[ j ] == "20:9" )
                    {
                        saw20By9 = true;
                    }
                }
                CHECK( saw20By9 );
            }
            else if( option.key == "HUDMapPosition" )
            {
                sawHudMapPosition = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "1" ) );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionValues.size() ), 4u );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionLabels.size() ), 4u );
                if( option.optionValues.size() == 4u &&
                    option.optionLabels.size() == 4u )
                {
                    CHECK_EQ( option.optionValues[ 0 ], std::string( "0" ) );
                    CHECK_EQ( option.optionValues[ 1 ], std::string( "1" ) );
                    CHECK_EQ( option.optionValues[ 2 ], std::string( "2" ) );
                    CHECK_EQ( option.optionValues[ 3 ], std::string( "3" ) );
                    CHECK_EQ( option.optionLabels[ 0 ],
                              std::string( "Arriba izquierda" ) );
                    CHECK_EQ( option.optionLabels[ 1 ],
                              std::string( "Arriba derecha" ) );
                    CHECK_EQ( option.optionLabels[ 2 ],
                              std::string( "Abajo izquierda" ) );
                    CHECK_EQ( option.optionLabels[ 3 ],
                              std::string( "Abajo derecha" ) );
                }
            }
            else if( option.key == "World" )
            {
                sawWorld = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "FOVMode" )
            {
                sawFovMode = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "4" ) );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionValues.size() ), 5u );
            }
            else if( option.key == "FOV" )
            {
                sawFov = true;
                CHECK( option.type == HackOptionType::Number );
                CHECK_EQ( option.defaultValue, std::string( "78" ) );
                CHECK( option.minimumValue <= 78.0f &&
                       option.maximumValue >= 78.0f );
            }
            else if( option.key == "BonusGame" )
            {
                sawBonusGame = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "HUD" )
            {
                sawHud = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "Menus" )
            {
                sawMenus = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "Cursor" )
            {
                sawCursor = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "Movies" )
            {
                sawMovies = true;
                CHECK( option.type == HackOptionType::Toggle );
                CHECK_EQ( option.defaultValue, std::string( "true" ) );
            }
            else if( option.key == "MovieLetterboxColour" )
            {
                sawMovieColour = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "0xFF000000" ) );
                CHECK( !option.optionValues.empty() );
            }
        }
        CHECK( sawAutomatic );
        CHECK( sawAspect );
        CHECK( sawHudMapPosition );
        CHECK( sawWorld );
        CHECK( sawFovMode );
        CHECK( sawFov );
        CHECK( sawBonusGame );
        CHECK( sawHud );
        CHECK( sawMenus );
        CHECK( sawCursor );
        CHECK( sawMovies );
        CHECK( sawMovieColour );

        const std::vector< HackOptionDefinition > letterboxOptions =
            MobileModLoader::Ui::GetHackOptionDefinitions(
                ModHackIds::Letterbox );
        CHECK_EQ( static_cast< unsigned int >( letterboxOptions.size() ), 2u );
        CHECK( MobileModLoader::Ui::HackHasOptions(
            ModHackIds::Letterbox ) );
        bool sawLetterboxAspect = false;
        bool sawLetterboxColour = false;
        for( std::size_t i = 0; i < letterboxOptions.size(); ++i )
        {
            const HackOptionDefinition& option = letterboxOptions[ i ];
            if( option.key == "AspectRatio" )
            {
                sawLetterboxAspect = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "4:3" ) );
                CHECK_EQ( static_cast< unsigned int >(
                              option.optionValues.size() ), 7u );
                bool saw20By9 = false;
                for( std::size_t j = 0; j < option.optionValues.size(); ++j )
                {
                    if( option.optionValues[ j ] == "20:9" &&
                        option.optionLabels[ j ] == "20:9" )
                    {
                        saw20By9 = true;
                    }
                }
                CHECK( saw20By9 );
            }
            else if( option.key == "Colour" )
            {
                sawLetterboxColour = true;
                CHECK( option.type == HackOptionType::Choice );
                CHECK_EQ( option.defaultValue, std::string( "0xFF000000" ) );
                CHECK( !option.optionValues.empty() );
            }
        }
        CHECK( sawLetterboxAspect );
        CHECK( sawLetterboxColour );
    }

    void TestModHackSettings()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=Low\n"
            "CommandLine=SPEEDOMETER\n" } );
        files.push_back( ArchiveFile{ "CustomLicenseScreenTime.ini",
            "[Miscellaneous]\n"
            "Time=2500\n" } );
        files.push_back( ArchiveFile{ "CustomText/English.ini", ToUtf16Le(
            "[CustomText]\n"
            "LOW_ONLY=low\n"
            "SHARED=from low\n"
            "QUOTED=Say \\\"hi\\\"\n"
            "ACCENTED=canci\xC3\xB3n\n"
            "BACKSLASH=C:\\\\Mods\\\\x\n"
            "EMPTY=\n"
            "DUP=first\n"
            "[Other]\n"
            "DUP=second\n" ) } );
        CHECK( writer.Write( dir + "/low.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=High\n"
            "CommandLine=-MANUALRESETDAMAGE SPEEDOMETER\n" } );
        files.push_back( ArchiveFile{ "CustomLicenseScreenTime.ini",
            "[Miscellaneous]\n"
            "Time=0\n" } );
        files.push_back( ArchiveFile{ "CustomText/English.ini", ToUtf16Le(
            "[CustomText]\n"
            "HIGH_ONLY=high\n"
            "SHARED=from high\n" ) } );
        CHECK( writer.Write( dir + "/high.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "low.lmlm", true ) );
        CHECK( manager.SetModEnabled( "high.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();

        // "high" is mounted last, so it wins.
        CHECK( manager.SetLoadOrder( { "low.lmlm", "high.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );

        std::string value;
        CHECK( MobileModLoader::GetHackSetting( "CustomLicenseScreenTime.ini",
                                                "Miscellaneous", "Time", value ) );
        CHECK_EQ( value, std::string( "0" ) );
        // File, section and key names are case-insensitive.
        CHECK( MobileModLoader::GetHackSetting( "customlicensescreentime.INI",
                                                "miscellaneous", "time", value ) );
        CHECK_EQ( value, std::string( "0" ) );
        // Meta.ini is metadata, not a hack INI.
        CHECK( !MobileModLoader::GetHackSetting( "Meta.ini", "Miscellaneous",
                                                 "Title", value ) );
        CHECK( !MobileModLoader::GetHackSetting( "CustomLicenseScreenTime.ini",
                                                 "Miscellaneous", "Missing", value ) );

        // CommandLine options of enabled mods are merged without duplicates.
        const std::string commandLine = MobileModLoader::GetModCommandLine();
        CHECK( commandLine.find( "SPEEDOMETER" ) != std::string::npos );
        CHECK( commandLine.find( "MANUALRESETDAMAGE" ) != std::string::npos );
        CHECK( commandLine.find( '-' ) == std::string::npos );
        const std::size_t first = commandLine.find( "SPEEDOMETER" );
        CHECK( first != std::string::npos &&
               commandLine.find( "SPEEDOMETER", first + 1 ) == std::string::npos );

        // CustomText overrides (UTF-16LE INI): highest priority mod wins.
        std::string textValue;
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "LOW_ONLY", textValue ) );
        CHECK_EQ( textValue, std::string( "low" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "english", "SHARED", textValue ) );
        CHECK_EQ( textValue, std::string( "from high" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "HIGH_ONLY", textValue ) );
        CHECK_EQ( textValue, std::string( "high" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "QUOTED", textValue ) );
        CHECK_EQ( textValue, std::string( "Say \"hi\"" ) );
        CHECK( !MobileModLoader::GetCustomTextOverride( "Spanish", "SHARED", textValue ) );
        CHECK( !MobileModLoader::GetCustomTextOverride( "English", "MISSING", textValue ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "ACCENTED", textValue ) );
        CHECK_EQ( textValue, std::string( "canci\xC3\xB3n" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "BACKSLASH", textValue ) );
        CHECK_EQ( textValue, std::string( "C:\\Mods\\x" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "EMPTY", textValue ) );
        CHECK( textValue.empty() );
        // Duplicate key in two sections: the first one wins.
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "DUP", textValue ) );
        CHECK_EQ( textValue, std::string( "first" ) );

        // Reversing the load order makes the low mod win.
        CHECK( manager.SetLoadOrder( { "high.lmlm", "low.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( MobileModLoader::GetHackSetting( "CustomLicenseScreenTime.ini",
                                                "Miscellaneous", "Time", value ) );
        CHECK_EQ( value, std::string( "2500" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "SHARED", textValue ) );
        CHECK_EQ( textValue, std::string( "from low" ) );

        // Disabled mods stop contributing.
        CHECK( manager.SetModEnabled( "low.lmlm", false ) );
        CHECK( manager.SetModEnabled( "high.lmlm", false ) );
        CHECK( MobileModLoader::GetModCommandLine().empty() );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestHackLevelSettings()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Parsing\n" } );
        files.push_back( ArchiveFile{ "CustomHeadlights.ini",
            "[CustomHeadlights]\n"
            "8=0.5\n"
            "9=-2\n"
            "10=9\n"
            "11=abc\n"
            "12=nan\n"
            "13=inf\n"
            "14=1.25\n"
            "[CustomTaillights]\n"
            "8=0.1\n" } );
        CHECK( writer.Write( dir + "/parsing.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "parsing.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        const unsigned long long revisionBefore = MobileModLoader::GetModContentRevision();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( MobileModLoader::GetModContentRevision() > revisionBefore );

        float value = 0.0f;
        // Level mapping: key 8 = L1 ... key 14 = L7.
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 0, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 0.5f );
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 1, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 0.0f ); // -2 clamped
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 2, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 4.0f ); // 9 clamped
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", 3, 8,
                                                      0.0f, 4.0f, value ) ); // abc
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", 4, 8,
                                                      0.0f, 4.0f, value ) ); // nan
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", 5, 8,
                                                      0.0f, 4.0f, value ) ); // inf
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 6, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 1.25f );

        // Out-of-range index / absent key.
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", 7, 8,
                                                      0.0f, 4.0f, value ) );
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", -1, 8,
                                                      0.0f, 4.0f, value ) );

        // The offset is what maps levels to keys: level 8 with offset 0 reads
        // the same "8" key as level 0 with offset 8.
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 8, 0,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 0.5f );

        // Missing section / file.
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "Missing", 0, 8,
                                                      0.0f, 4.0f, value ) );
        CHECK( !MobileModLoader::GetHackLevelSetting( "Other.ini",
                                                      "CustomHeadlights", 0, 8,
                                                      0.0f, 4.0f, value ) );

        // Taillights are a separate table.
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomTaillights", 0, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK( value > 0.09f && value < 0.11f );

        // A second mod overrides one key; the rest keep the lower mod's value.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Higher\n" } );
        files.push_back( ArchiveFile{ "CustomHeadlights.ini",
                                      "[CustomHeadlights]\n8=0.25\n" } );
        CHECK( writer.Write( dir + "/higher.lmlm", files ) );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "higher.lmlm", true ) );
        CHECK( manager.SetLoadOrder( { "parsing.lmlm", "higher.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 0, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 0.25f );
        CHECK( MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                     "CustomHeadlights", 6, 8,
                                                     0.0f, 4.0f, value ) );
        CHECK_EQ( value, 1.25f );

        // Disabled mods provide nothing.
        CHECK( manager.SetModEnabled( "higher.lmlm", false ) );
        CHECK( manager.SetModEnabled( "parsing.lmlm", false ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( !MobileModLoader::GetHackLevelSetting( "CustomHeadlights.ini",
                                                      "CustomHeadlights", 0, 8,
                                                      0.0f, 4.0f, value ) );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    const MobileModLoader::ModInfo* FindModInfo( const MobileModLoader::ModManager& manager,
                                                 const std::string& fileName )
    {
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            if( manager.GetMods()[ i ].fileName == fileName )
            {
                return &manager.GetMods()[ i ];
            }
        }
        return NULL;
    }

    std::string gTransformPath;
    std::string gTransformFormat;
    std::string gTransformInput;

    bool FakeAudioTransform( const std::string& gamePath,
                             const std::string& requestedFormat,
                             const std::vector< unsigned char >& input,
                             std::string& output )
    {
        gTransformPath = gamePath;
        gTransformFormat = requestedFormat;
        gTransformInput.assign( input.begin(), input.end() );
        output = "RSD:";
        output.append( input.begin(), input.end() );
        return true;
    }

    void TestOptionalHackAndAudioRedirect()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Audio\n"
            "RequiredHack=OggVorbisSupport\n"
            "OptionalHack=RestoreWaspDestroyDialog\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/sound/test.ogg", "OGGDATA" } );
        CHECK( writer.Write( dir + "/audio.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "audio.lmlm", true ) );

        bool found = false;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            const MobileModLoader::ModInfo& info = manager.GetMods()[ i ];
            if( info.fileName != "audio.lmlm" )
            {
                continue;
            }
            found = true;
            CHECK_EQ( static_cast< unsigned int >(
                          info.capabilities.requiredHacks.size() ), 1u );
            CHECK_EQ( static_cast< unsigned int >(
                          info.capabilities.optionalHacks.size() ), 1u );
        }
        CHECK( found );
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            "OggVorbisSupport" ) );
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            "RestoreWaspDestroyDialog" ) );
        CHECK( !MobileModLoader::IsHackRequestedByEnabledMod(
            "CustomCharacterSupport" ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        const MobileModLoader::RefreshResult refreshed =
            registry.RefreshIfNeeded( manager );
        CHECK( refreshed == MobileModLoader::RefreshResult::Published ||
               refreshed == MobileModLoader::RefreshResult::Unchanged );
        const std::shared_ptr< const MobileModLoader::VfsSnapshot > snapshot =
            registry.GetSnapshot();
        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap >
            redirects = registry.GetRedirectMap();
        CHECK( snapshot.get() != NULL );
        if( !snapshot )
        {
            manager.SetModsDirectory( std::string() );
            RemoveTree( dir );
            return;
        }

        // No hook: the .ogg is not transformed, so the .rsd path is not
        // handled by the loader and RAD falls back to the base game file.
        MobileModLoader::SetModFileTransformHook( NULL );
        MML_RadSource* source = NULL;
        unsigned int size = 0;
        std::string error;
        CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                      snapshot, redirects, NULL, "sound\\test.rsd",
                      &source, &size, error ),
                  MobileModLoader::RadSourceNotHandled );
        CHECK( source == NULL );

        // With the codec hook, .rsd -> .ogg conversion is served in memory.
        gTransformPath.clear();
        gTransformFormat.clear();
        gTransformInput.clear();
        MobileModLoader::SetModFileTransformHook( &FakeAudioTransform );
        source = NULL;
        size = 0;
        error.clear();
        CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                      snapshot, redirects, NULL, "sound\\test.rsd",
                      &source, &size, error ),
                  MobileModLoader::RadSourceCreated );
        CHECK( source != NULL );
        if( source != NULL )
        {
            CHECK_EQ( gTransformFormat, std::string( "rsd" ) );
            CHECK( gTransformPath.find( "test.rsd" ) != std::string::npos );
            CHECK_EQ( gTransformInput, std::string( "OGGDATA" ) );
            CHECK_EQ( size, static_cast< unsigned int >( 11 ) );
            std::vector< unsigned char > data( size );
            CHECK( MML_RadSourceRead( source, 0, &data[ 0 ], size ) );
            CHECK_EQ( std::string( data.begin(), data.end() ),
                      std::string( "RSD:OGGDATA" ) );
            MML_RadSourceRelease( source );
        }

        // The .ogg path itself is served verbatim.
        source = NULL;
        size = 0;
        error.clear();
        CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                      snapshot, redirects, NULL, "sound\\test.ogg",
                      &source, &size, error ),
                  MobileModLoader::RadSourceCreated );
        CHECK( source != NULL );
        if( source != NULL )
        {
            std::vector< unsigned char > data( size );
            CHECK( MML_RadSourceRead( source, 0, &data[ 0 ], size ) );
            CHECK_EQ( std::string( data.begin(), data.end() ),
                      std::string( "OGGDATA" ) );
            MML_RadSourceRelease( source );
        }

        // RAD sound resources are opened by the lockdown string key
        // ("0x<hash>") after SetResourceLockdown. The registered key -> path
        // map must let the VFS callback serve the mod file for that key while
        // unknown keys stay unhandled for the cement libraries.
        const unsigned int soundKey = 0x2468ACE0u;
        MobileModLoader::RegisterSoundResourcePath(
            soundKey, "sound\\test.ogg" );
        std::string resolvedSoundPath;
        CHECK( MobileModLoader::ResolveRadSoundPath(
            "0x2468ace0", resolvedSoundPath ) );
        CHECK_EQ( resolvedSoundPath, std::string( "sound\\test.ogg" ) );
        CHECK( MobileModLoader::ResolveRadSoundPath(
            "0X2468ACE0", resolvedSoundPath ) );
        CHECK( !MobileModLoader::ResolveRadSoundPath(
            "0xdeadbeef", resolvedSoundPath ) );
        CHECK( !MobileModLoader::ResolveRadSoundPath(
            "0xzz", resolvedSoundPath ) );
        CHECK( !MobileModLoader::ResolveRadSoundPath(
            "sound\\test.ogg", resolvedSoundPath ) );

        source = NULL;
        size = 0;
        CHECK_EQ( MML_RadSourceCreate( "0x2468ace0", "/", &source, &size,
                                       NULL, 0 ), 1 );
        CHECK( source != NULL );
        if( source != NULL )
        {
            std::vector< unsigned char > data( size );
            CHECK( MML_RadSourceRead( source, 0, &data[ 0 ], size ) );
            CHECK_EQ( std::string( data.begin(), data.end() ),
                      std::string( "OGGDATA" ) );
            MML_RadSourceRelease( source );
        }
        source = NULL;
        size = 0;
        CHECK_EQ( MML_RadSourceCreate( "0xdeadbeef", "/", &source, &size,
                                       NULL, 0 ), 0 );
        CHECK( source == NULL );

        MobileModLoader::SetModFileTransformHook( NULL );
        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestHackRegistry()
    {
        using MobileModLoader::CapabilityStatus;
        using MobileModLoader::HackRegistry;
        using MobileModLoader::HackResolution;

        const HackRegistry& builtin = HackRegistry::GetInstance();

        // Real dependency from the launcher metadata.
        const HackResolution flac = builtin.Resolve( { "FLACSupport" } );
        CHECK_EQ( flac.requirements.size(), static_cast< std::size_t >( 2 ) );
        CHECK( flac.Find( "flacsupport" ) != NULL );
        CHECK( flac.Find( "customaudioformatsupport" ) != NULL );
        CHECK_EQ( flac.Find( "customaudioformatsupport" )->parent,
                  std::string( "flacsupport" ) );
        CHECK( !flac.Find( "customaudioformatsupport" )->direct );

        // Transitive: CustomFiles -> CustomModSaveData -> CustomSaveData.
        const HackResolution files = builtin.Resolve( { "CustomFiles" } );
        CHECK( files.Find( "customfiles" ) != NULL );
        CHECK( files.Find( "luasupport" ) != NULL );
        CHECK( files.Find( "custommodsavedata" ) != NULL );
        CHECK( files.Find( "customsavedata" ) != NULL );
        CHECK_EQ( files.Find( "customsavedata" )->parent,
                  std::string( "custommodsavedata" ) );

        // Alias.
        const HackResolution alias =
            builtin.Resolve( { "CustomVideoResolutionSupport" } );
        CHECK_EQ( alias.requirements.size(), static_cast< std::size_t >( 1 ) );
        CHECK( alias.Find( "increasedvideoresolutionsupport" ) != NULL );
        CHECK_EQ( alias.requirements[ 0 ].declaredAs,
                  std::string( "CustomVideoResolutionSupport" ) );

        // The seven hacks required by A Long Long Night now resolve to
        // Partial engine hooks instead of Unsupported/missing entries.
        const char* const longNightHacks[] = {
            ModHackIds::PhoneBoothPreviewSupport3D,
            ModHackAliasIds::CustomCarShopSupport,
            ModHackIds::CustomShopSupport,
            ModHackIds::CustomMissionSkipFailCounts,
            ModHackIds::CustomSkinPreviewAnimations,
            ModHackIds::IncreasedVideoResolutionSupport,
            ModHackIds::NoBonusGame
        };
        const HackResolution longNight = builtin.Resolve(
            std::vector< std::string >(
                longNightHacks,
                longNightHacks + sizeof( longNightHacks ) /
                    sizeof( longNightHacks[ 0 ] ) ) );
        CHECK_EQ( longNight.requirements.size(),
                  static_cast< std::size_t >( 6 ) );
        for( std::size_t i = 0; i < longNight.requirements.size(); ++i )
        {
            CHECK( longNight.requirements[ i ].status ==
                   CapabilityStatus::Partial );
        }
        CHECK( longNight.Find( ModHackIds::CustomShopSupport ) != NULL );
        const std::size_t directCount = [ & ]() -> std::size_t
        {
            std::size_t count = 0;
            for( std::size_t i = 0; i < longNight.requirements.size(); ++i )
            {
                if( longNight.requirements[ i ].direct )
                {
                    ++count;
                }
            }
            return count;
        }();
        CHECK_EQ( directCount, static_cast< std::size_t >( 6 ) );

        // Repeated declarations are de-duplicated.
        const HackResolution duplicate =
            builtin.Resolve( { "CustomFiles", "customfiles", "CUSTOMFILES" } );
        CHECK_EQ( duplicate.requirements.size(), files.requirements.size() );

        // Statuses.
        CHECK( builtin.GetStatus( "Direct3D9" ) == CapabilityStatus::NotApplicable );
        CHECK( builtin.GetStatus( "CustomFiles" ) == CapabilityStatus::Supported );
        CHECK( builtin.GetStatus( "LuaSupport" ) == CapabilityStatus::Partial );
        CHECK( builtin.GetStatus( "OggVorbisSupport" ) == CapabilityStatus::Partial );
        CHECK( builtin.GetStatus( "RoadNames" ) == CapabilityStatus::Partial );
        // CustomRoadBehaviour's launcher dependency is covered instead of
        // being reported as an unknown/missing hack.
        const HackResolution roadBehaviour =
            builtin.Resolve( { "CustomRoadBehaviour" } );
        CHECK( roadBehaviour.Find( "roadnames" ) != NULL );
        CHECK( roadBehaviour.Find( "roadnames" )->status ==
               CapabilityStatus::Partial );
        // Ogg Vorbis depends on the generic audio format support umbrella.
        const HackResolution ogg = builtin.Resolve( { "OGGVorbisSupport" } );
        CHECK( ogg.Find( "oggvorbissupport" ) != NULL );
        CHECK( ogg.Find( "customaudioformatsupport" ) != NULL );
        CHECK_EQ( ogg.Find( "customaudioformatsupport" )->parent,
                  std::string( "oggvorbissupport" ) );
        CHECK( builtin.GetStatus( "NoSuchHack" ) == CapabilityStatus::Unsupported );

        // Synthetic registry: cycles and unknown dependencies.
        HackRegistry synthetic;
        HackRegistry::Entry entry;
        entry.id = "x";
        entry.requiredHacks.push_back( "y" );
        synthetic.Add( entry );
        entry = HackRegistry::Entry();
        entry.id = "y";
        entry.requiredHacks.push_back( "x" );
        synthetic.Add( entry );
        entry = HackRegistry::Entry();
        entry.id = "needsghost";
        entry.requiredHacks.push_back( "ghost" );
        synthetic.Add( entry );

        const HackResolution cycle = synthetic.Resolve( { "x" } );
        CHECK_EQ( cycle.requirements.size(), static_cast< std::size_t >( 2 ) );
        CHECK_EQ( cycle.cycles.size(), static_cast< std::size_t >( 1 ) );
        CHECK( cycle.cycles[ 0 ].find( "x -> y -> x" ) != std::string::npos );

        const HackResolution ghost = synthetic.Resolve( { "needsghost" } );
        CHECK( ghost.Find( "ghost" ) != NULL );
        CHECK( ghost.Find( "ghost" )->status == CapabilityStatus::Unsupported );
    }

    void TestHackIdContract()
    {
        using MobileModLoader::CanonicalHackId;
        using MobileModLoader::CapabilityStatus;
        using MobileModLoader::HackRegistry;

        const HackRegistry& registry = HackRegistry::GetInstance();
        const char* const ids[] = {
            ModHackIds::NoCheats,
            ModHackIds::NoJumpLimit,
            ModHackIds::NoTimeLimits,
            ModHackIds::UnlockAllMissions,
            ModHackIds::UnlockAllOutfits,
            ModHackIds::UnlockAllVehicles,
            ModHackIds::UnlockBonusGame,
            ModHackIds::CancellableInitialWalk,
            ModHackIds::NoAudio,
            ModHackIds::OrbitCamera,
            ModHackIds::InvertCameraControls,
            ModHackIds::FreeCamera,
            ModHackIds::DrunkCamera,
            ModHackIds::NoAutomaticSavedGameLoad,
            ModHackIds::NoSavedGames,
            ModHackIds::PerLevelCoinCount,
            ModHackIds::ReplayableBonusMissions,
            ModHackIds::SkipMainMenu,
            ModHackIds::StartingCoins,
            ModHackIds::BugFixes,
            ModHackIds::RestoreWaspDestroyDialog,
            ModHackIds::Antialiasing,
            ModHackIds::HoverCarRefraction,
            ModHackIds::LensFlare,
            ModHackIds::SphereMaps,
            ModHackIds::FrameLimiter,
            ModHackIds::FrameRateCounter,
            ModHackIds::AspectRatioSupport,
            ModHackIds::Letterbox,
            ModHackIds::InteriorJumping,
            ModHackIds::InteriorKicking,
            ModHackIds::InteriorSprinting,
            ModHackIds::NoIntroductionMovies,
            ModHackIds::SkippableFMVs,
            ModHackIds::SkippableStartCameras,
            ModHackIds::FlippableCars,
            ModHackIds::NoExplosionExitDelay,
            ModHackIds::NoFastCarReset,
            ModHackIds::OneTapPlayerCarDeath,
            ModHackIds::NoCoins,
            ModHackIds::NoGags,
            ModHackIds::NoHitAndRunMusic,
            ModHackIds::NoHitAndRun,
            ModHackIds::NoPedestrians,
            ModHackIds::NoSuppressedDrivers,
            ModHackIds::NoTraffic,
            ModHackIds::NoWrenches,
            ModHackIds::AdditionalScriptFunctionality,
            ModHackIds::DynamicTreeNodeEntityLimits,
            ModHackIds::FileSystemRCFs,
            ModHackIds::IncreasedRewardLimits,
            ModHackIds::CustomCharacterSupport,
            ModHackIds::OverrideShaderParameters,
            ModHackIds::VideoTextureSupport,
            ModHackIds::OggVorbisSupport,
            ModHackIds::CustomSaveData,
            ModHackIds::CustomModSaveData,
            ModHackIds::CustomMainMenuItems,
            ModHackIds::CustomMissionSkipFailCounts,
            ModHackIds::CustomSkinPreviewAnimations,
            ModHackIds::CustomShopSupport,
            ModHackIds::PhoneBoothPreviewSupport3D,
            ModHackIds::IncreasedVideoResolutionSupport,
            ModHackIds::NoBonusGame,
            ModHackIds::CustomRewardQuestSupport,
            ModHackIds::CustomAnimationSetSupport,
            ModHackIds::WalkerCameraDataSupport,
            ModHackIds::NoMainMenuCameraAnimations,
            ModHackIds::HUDMapIgnorePlayerHeight,
            ModHackIds::RefractionShaderSupport,
            ModHackIds::CustomVertexShaderSupport
        };
        const std::size_t idCount = sizeof( ids ) / sizeof( ids[ 0 ] );

        for( std::size_t i = 0; i < idCount; ++i )
        {
            CHECK( ids[ i ] != NULL && ids[ i ][ 0 ] != '\0' );
            const std::string canonical = CanonicalHackId( ids[ i ] );
            CHECK_EQ( canonical, MobileModLoader::PathUtils::ToLowerAscii( ids[ i ] ) );
            CHECK( registry.Find( ids[ i ] ) != NULL );
            CHECK_EQ( CanonicalHackId( canonical ), canonical );
            for( std::size_t j = 0; j < i; ++j )
            {
                CHECK( CanonicalHackId( ids[ i ] ) != CanonicalHackId( ids[ j ] ) );
            }
        }

        // The old persisted/registry spelling must keep resolving to the
        // engine's canonical NoHitAndRun ID.
        CHECK_EQ( CanonicalHackId( ModHackIds::NoHitAndRun ),
                  std::string( "nohitandrun" ) );
        CHECK_EQ( CanonicalHackId( ModHackAliasIds::NoHitAndRuns ),
                  std::string( "nohitandrun" ) );
        CHECK_EQ( CanonicalHackId( "NoHitAndRuns" ),
                  std::string( "nohitandrun" ) );
        const HackRegistry::Entry* canonicalNoHit =
            registry.Find( ModHackIds::NoHitAndRun );
        const HackRegistry::Entry* legacyNoHit =
            registry.Find( ModHackAliasIds::NoHitAndRuns );
        CHECK( canonicalNoHit != NULL );
        CHECK( canonicalNoHit == legacyNoHit );
        if( canonicalNoHit != NULL )
        {
            CHECK( canonicalNoHit->status == CapabilityStatus::Partial );
            CHECK( canonicalNoHit->builtin );
            CHECK( canonicalNoHit->visibleInHacksTab );
        }

        // Pre-existing alias still canonicalizes as before.
        CHECK_EQ( CanonicalHackId( ModHackAliasIds::CustomVideoResolutionSupport ),
                  std::string( "increasedvideoresolutionsupport" ) );
        // Legacy CustomCarShopSupport resolves to CustomShopSupport.
        CHECK_EQ( CanonicalHackId( ModHackAliasIds::CustomCarShopSupport ),
                  std::string( "customshopsupport" ) );
        const HackRegistry::Entry* shopSupport =
            registry.Find( ModHackAliasIds::CustomCarShopSupport );
        CHECK( shopSupport != NULL );
        if( shopSupport != NULL )
        {
            CHECK( shopSupport == registry.Find( ModHackIds::CustomShopSupport ) );
            CHECK( shopSupport->status == CapabilityStatus::Partial );
        }
        // Legacy WalkerCameraDataBugFixTest resolves to WalkerCameraDataSupport.
        CHECK_EQ( CanonicalHackId( ModHackAliasIds::WalkerCameraDataBugFixTest ),
                  std::string( "walkercameradatasupport" ) );
        const HackRegistry::Entry* walkerSupport =
            registry.Find( ModHackAliasIds::WalkerCameraDataBugFixTest );
        CHECK( walkerSupport != NULL );
        if( walkerSupport != NULL )
        {
            CHECK( walkerSupport ==
                   registry.Find( ModHackIds::WalkerCameraDataSupport ) );
            CHECK( walkerSupport->status == CapabilityStatus::Partial );
        }
        const char* const newPartialHacks[] = {
            ModHackIds::CustomMissionSkipFailCounts,
            ModHackIds::CustomSkinPreviewAnimations,
            ModHackIds::PhoneBoothPreviewSupport3D,
            ModHackIds::IncreasedVideoResolutionSupport,
            ModHackIds::NoBonusGame,
            ModHackIds::CustomRewardQuestSupport,
            ModHackIds::CustomAnimationSetSupport,
            ModHackIds::WalkerCameraDataSupport,
            ModHackIds::NoMainMenuCameraAnimations,
            ModHackIds::HUDMapIgnorePlayerHeight,
            ModHackIds::RefractionShaderSupport,
            ModHackIds::CustomVertexShaderSupport
        };
        for( std::size_t i = 0;
             i < sizeof( newPartialHacks ) / sizeof( newPartialHacks[ 0 ] );
             ++i )
        {
            const HackRegistry::Entry* entry =
                registry.Find( newPartialHacks[ i ] );
            CHECK( entry != NULL );
            if( entry != NULL )
            {
                CHECK( entry->status == CapabilityStatus::Partial );
                CHECK( !entry->builtin );
            }
        }

        // Hacks-tab visibility and ordering come from the catalog entries.
        const char* const visible[] = {
            ModHackIds::NoCheats,
            ModHackIds::NoJumpLimit,
            ModHackIds::NoTimeLimits,
            ModHackIds::UnlockAllMissions,
            ModHackIds::UnlockAllOutfits,
            ModHackIds::UnlockAllVehicles,
            ModHackIds::UnlockBonusGame,
            ModHackIds::CancellableInitialWalk,
            ModHackIds::NoAudio,
            ModHackIds::OrbitCamera,
            ModHackIds::InvertCameraControls,
            ModHackIds::FreeCamera,
            ModHackIds::DrunkCamera,
            ModHackIds::NoAutomaticSavedGameLoad,
            ModHackIds::NoSavedGames,
            ModHackIds::PerLevelCoinCount,
            ModHackIds::ReplayableBonusMissions,
            ModHackIds::SkipMainMenu,
            ModHackIds::StartingCoins,
            ModHackIds::BugFixes,
            ModHackIds::RestoreWaspDestroyDialog,
            ModHackIds::Antialiasing,
            ModHackIds::HoverCarRefraction,
            ModHackIds::LensFlare,
            ModHackIds::SphereMaps,
            ModHackIds::FrameLimiter,
            ModHackIds::FrameRateCounter,
            ModHackIds::AspectRatioSupport,
            ModHackIds::Letterbox,
            ModHackIds::InteriorJumping,
            ModHackIds::InteriorKicking,
            ModHackIds::InteriorSprinting,
            ModHackIds::NoIntroductionMovies,
            ModHackIds::SkippableFMVs,
            ModHackIds::SkippableStartCameras,
            ModHackIds::FlippableCars,
            ModHackIds::NoExplosionExitDelay,
            ModHackIds::NoFastCarReset,
            ModHackIds::OneTapPlayerCarDeath,
            ModHackIds::NoCoins,
            ModHackIds::NoGags,
            ModHackIds::NoHitAndRunMusic,
            ModHackIds::NoHitAndRun,
            ModHackIds::NoPedestrians,
            ModHackIds::NoSuppressedDrivers,
            ModHackIds::NoTraffic,
            ModHackIds::NoWrenches
        };
        CHECK_EQ( sizeof( visible ) / sizeof( visible[ 0 ] ),
                  static_cast< std::size_t >( 47 ) );
        std::size_t visibleCount = 0;
        const std::vector< HackRegistry::Entry > entries = registry.GetEntries();
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].builtin && entries[ i ].visibleInHacksTab )
            {
                ++visibleCount;
            }
        }
        CHECK_EQ( visibleCount, static_cast< std::size_t >( 47 ) );
        for( std::size_t i = 0;
             i < sizeof( visible ) / sizeof( visible[ 0 ] ); ++i )
        {
            const HackRegistry::Entry* entry = registry.Find( visible[ i ] );
            CHECK( entry != NULL );
            if( entry != NULL )
            {
                CHECK( entry->visibleInHacksTab );
                CHECK_EQ( entry->displayOrder, static_cast< int >( i ) );
            }
        }
        const HackRegistry::Entry* hidden = registry.Find( "customfiles" );
        CHECK( hidden != NULL );
        if( hidden != NULL )
        {
            CHECK( !hidden->builtin );
            CHECK( !hidden->visibleInHacksTab );
            CHECK_EQ( hidden->displayOrder, -1 );
        }
    }

    void TestHackAliasPersistence()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const std::string path = dir + "/ModLoader.ini";
        CHECK( WriteFile( path,
            "[Mods]\n"
            "Enabled=KeepMe.lmlm\n"
            "Disabled=DropMe.lmlm\n"
            "[LoadOrder]\n"
            "Mod=KeepMe.lmlm\n"
            "Mod=DropMe.lmlm\n"
            "[Interface]\n"
            "CompactSidebar=1\n"
            "ShowModDependencyButton=1\n"
            "[Hacks]\n"
            "Enabled=nohitandruns\n"
            "[HackOptions]\n"
            "Option.nohitandruns.Volume=7\n"
            "Option.nohitandruns.MixedCase=KeepCase Value\n" ) );

        MobileModLoader::ModSettings settings;
        CHECK( settings.Load( path, MobileModLoader::CanonicalHackId ) );
        CHECK( settings.IsEnabled( "KeepMe.lmlm" ) );
        CHECK( !settings.IsEnabled( "DropMe.lmlm" ) );
        CHECK( settings.IsHackEnabled( "NoHitAndRun", false ) );
        CHECK( settings.HasHackEnabled( "NoHitAndRun" ) );
        CHECK( !settings.HasHackEnabled( "nohitandruns" ) ); // already canonical in memory
        CHECK_EQ( settings.GetLoadOrder().size(), static_cast< std::size_t >( 2 ) );
        if( settings.GetLoadOrder().size() == 2 )
        {
            CHECK_EQ( settings.GetLoadOrder()[ 0 ], std::string( "keepme.lmlm" ) );
            CHECK_EQ( settings.GetLoadOrder()[ 1 ], std::string( "dropme.lmlm" ) );
        }
        CHECK( settings.IsCompactSidebar() );
        CHECK( settings.IsModDependencyButtonVisible() );

        std::string option;
        CHECK( settings.GetHackOption( "NoHitAndRun", "volume", option ) );
        CHECK_EQ( option, std::string( "7" ) );
        CHECK( settings.GetHackOption( "NoHitAndRun", "mixedcase", option ) );
        CHECK_EQ( option, std::string( "KeepCase Value" ) );

        // Saving after a normalized load writes the canonical ID.
        CHECK( settings.Save() );
        MobileModLoader::ModSettings rawReload;
        CHECK( rawReload.Load( path ) );
        CHECK( rawReload.IsHackEnabled( "NoHitAndRun", false ) );
        CHECK( rawReload.GetHackOption( "NoHitAndRun", "volume", option ) );
        CHECK_EQ( option, std::string( "7" ) );

        // ModManager exposes the same alias handling to runtime consumers.
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        CHECK( manager.LoadModSettings( path ) );
        CHECK( manager.IsBuiltinHackEnabled( "NoHitAndRun", false ) );
        CHECK( manager.IsBuiltinHackEnabled( "nohitandruns", false ) );
        CHECK( manager.GetBuiltinHackOption( "NoHitAndRun", "volume", option ) );
        CHECK_EQ( option, std::string( "7" ) );
        CHECK( manager.GetBuiltinHackOption( "nohitandruns", "volume", option ) );
        CHECK_EQ( option, std::string( "7" ) );
        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );

        // Alias and canonical entries are resolved by file order; the last
        // matching entry wins for both toggles and options.
        CHECK( WriteFile( path,
            "[Hacks]\n"
            "Enabled=nohitandruns\n"
            "Disabled=NoHitAndRun\n"
            "[HackOptions]\n"
            "Option.nohitandruns.Volume=1\n"
            "Option.NoHitAndRun.Volume=2\n" ) );
        MobileModLoader::ModSettings lastDisabled;
        CHECK( lastDisabled.Load( path, MobileModLoader::CanonicalHackId ) );
        CHECK( !lastDisabled.IsHackEnabled( "NoHitAndRun", true ) );
        CHECK( lastDisabled.GetHackOption( "NoHitAndRun", "volume", option ) );
        CHECK_EQ( option, std::string( "2" ) );

        CHECK( WriteFile( path,
            "[Hacks]\n"
            "Disabled=nohitandruns\n"
            "Enabled=NoHitAndRun\n" ) );
        MobileModLoader::ModSettings lastEnabled;
        CHECK( lastEnabled.Load( path, MobileModLoader::CanonicalHackId ) );
        CHECK( lastEnabled.IsHackEnabled( "NoHitAndRun", false ) );

        RemoveTree( dir );
    }

    MobileModLoader::CompatibilityInputMod MakeEngineMod(
        const std::string& fileName, bool enabled,
        const std::string& internalName = std::string() )
    {
        MobileModLoader::CompatibilityInputMod mod;
        mod.fileName = fileName;
        mod.enabled = enabled;
        mod.valid = true;
        mod.metadata.internalName = internalName;
        return mod;
    }

    MobileModLoader::ModDeclaration MakeEngineDeclaration(
        MobileModLoader::ModDeclarationKind kind, const std::string& value,
        const std::string& section = "Miscellaneous",
        unsigned int sectionIndex = 1 )
    {
        MobileModLoader::ModDeclaration declaration;
        declaration.kind = kind;
        declaration.value = value;
        declaration.section = section;
        declaration.sectionIndex = sectionIndex;
        return declaration;
    }

    void AddEngineDeclaration(
        MobileModLoader::CompatibilityInputMod& mod,
        MobileModLoader::ModDeclarationKind kind, const std::string& value,
        const std::string& section = "Miscellaneous",
        unsigned int sectionIndex = 1 )
    {
        mod.metadata.declarations.push_back(
            MakeEngineDeclaration( kind, value, section, sectionIndex ) );
    }

    void AddTestHack( MobileModLoader::HackRegistry& catalog,
                      const std::string& id,
                      MobileModLoader::CapabilityStatus status,
                      const std::string& requiredHack = std::string() )
    {
        MobileModLoader::HackRegistry::Entry entry;
        entry.id = id;
        entry.status = status;
        if( !requiredHack.empty() )
        {
            entry.requiredHacks.push_back( requiredHack );
        }
        catalog.Add( entry );
    }

    const MobileModLoader::CompatibilityDiagnostic* FindEngineDiagnostic(
        const MobileModLoader::ModCompatibilityReport& report,
        MobileModLoader::DiagnosticCode code,
        const char* relatedMod = NULL, const char* relatedHack = NULL )
    {
        for( std::size_t i = 0; i < report.diagnostics.size(); ++i )
        {
            const MobileModLoader::CompatibilityDiagnostic& diagnostic =
                report.diagnostics[ i ];
            if( diagnostic.code != code )
            {
                continue;
            }
            if( relatedMod != NULL &&
                diagnostic.relatedMod != std::string( relatedMod ) )
            {
                continue;
            }
            if( relatedHack != NULL &&
                diagnostic.relatedHack != std::string( relatedHack ) )
            {
                continue;
            }
            return &diagnostic;
        }
        return NULL;
    }

    int CountEngineDiagnostics(
        const MobileModLoader::ModCompatibilityReport& report,
        MobileModLoader::DiagnosticCode code,
        const char* relatedMod = NULL, const char* relatedHack = NULL )
    {
        int count = 0;
        for( std::size_t i = 0; i < report.diagnostics.size(); ++i )
        {
            const MobileModLoader::CompatibilityDiagnostic& diagnostic =
                report.diagnostics[ i ];
            if( diagnostic.code != code )
            {
                continue;
            }
            if( relatedMod != NULL &&
                diagnostic.relatedMod != std::string( relatedMod ) )
            {
                continue;
            }
            if( relatedHack != NULL &&
                diagnostic.relatedHack != std::string( relatedHack ) )
            {
                continue;
            }
            ++count;
        }
        return count;
    }

    std::string EngineDiagnosticSignature(
        const MobileModLoader::CompatibilityDiagnostic& diagnostic )
    {
        std::string out;
        out += std::to_string( static_cast< int >( diagnostic.code ) );
        out += "|";
        out += std::to_string( static_cast< int >( diagnostic.severity ) );
        out += "|";
        out += diagnostic.sourceMod + "|" + diagnostic.declaringMod + "|";
        out += diagnostic.relatedMod + "|" + diagnostic.relatedHack + "|";
        out += diagnostic.optional ? "opt|" : "req|";
        out += std::to_string( diagnostic.depth ) + "|";
        out += diagnostic.path + "|";
        out += diagnostic.hasDeclaration ? "decl|" : "nodecl|";
        if( diagnostic.hasDeclaration )
        {
            out += std::to_string(
                static_cast< int >( diagnostic.declaration.kind ) );
            out += "|" + diagnostic.declaration.value + "|";
            out += diagnostic.declaration.section + "|";
            out += std::to_string( diagnostic.declaration.sectionIndex ) + "|";
        }
        for( std::size_t i = 0; i < diagnostic.relatedMods.size(); ++i )
        {
            out += diagnostic.relatedMods[ i ] + ",";
        }
        out += "|" + diagnostic.message;
        return out;
    }

    std::string EngineReportSignature(
        const MobileModLoader::ModCompatibilityReport& report )
    {
        std::string out = report.fileName + "\n";
        for( std::size_t i = 0; i < report.diagnostics.size(); ++i )
        {
            out += EngineDiagnosticSignature( report.diagnostics[ i ] );
            out += "\n";
        }
        return out;
    }

    void TestDependencyDeclarations()
    {
        using MobileModLoader::IniFile;
        using MobileModLoader::ModDeclaration;
        using MobileModLoader::ModDeclarationKind;
        using MobileModLoader::ModMetadata;

        const std::string text =
            "[Unknown]\n"
            "UnknownKey=ignored\n"
            "[Other]\n"
            "RequiredHack=CustomFiles\n"
            "OptionalHack=RestoreWaspDestroyDialog\n"
            "RequiredMod=MissingModOne\n"
            "ConflictingMod=OtherModOne\n"
            "ConflictingHack=SomeHack\n"
            "SupportedMod=SupportedOne\n"
            "RequiredFramework=FrameworkReq\n"
            "OptionalFramework=FrameworkOpt\n"
            "RequiredLauncher=1.2.3\n"
            "UnsupportedLauncher=1.4.0\n"
            "Exclusive=true\n"
            "ForceOverride=1\n"
            "IgnoreConflicts=yes\n"
            "Main=true\n"
            "Framework=false\n"
            "UnknownOther=ignored\n"
            "[MobileModLoader]\n"
            "RequiredHack=CustomText\n"
            "UnknownExtension=ignored\n"
            "OptionalFramework=FrameworkOpt2\n"
            "[Setting]\n"
            "Name=Choice\n"
            "Type=TickBox\n"
            "RequiredMod=FromSetting\n"
            "[Miscellaneous]\n"
            "Title=Declarations\n"
            "RequiredHack=CustomLimits\n"
            "RequiredHack=\n"
            "ConflictingMod=OtherModTwo\n";

        IniFile ini;
        ini.Parse( text );
        ModMetadata metadata;
        MobileModLoader::ExtractMetadata( ini, "stem", metadata );

        CHECK_EQ( metadata.name, std::string( "Declarations" ) );
        CHECK_EQ( metadata.settings.size(), static_cast< std::size_t >( 1 ) );
        if( metadata.settings.size() == 1 )
        {
            CHECK_EQ( metadata.settings[ 0 ].name, std::string( "Choice" ) );
        }

        struct ExpectedDeclaration
        {
            ModDeclarationKind kind;
            const char* value;
            const char* section;
            unsigned int sectionIndex;
        };
        const ExpectedDeclaration expected[] = {
            { ModDeclarationKind::RequiredHack, "CustomFiles", "Other", 2 },
            { ModDeclarationKind::OptionalHack, "RestoreWaspDestroyDialog", "Other", 2 },
            { ModDeclarationKind::RequiredMod, "MissingModOne", "Other", 2 },
            { ModDeclarationKind::ConflictingMod, "OtherModOne", "Other", 2 },
            { ModDeclarationKind::ConflictingHack, "SomeHack", "Other", 2 },
            { ModDeclarationKind::SupportedMod, "SupportedOne", "Other", 2 },
            { ModDeclarationKind::RequiredFramework, "FrameworkReq", "Other", 2 },
            { ModDeclarationKind::OptionalFramework, "FrameworkOpt", "Other", 2 },
            { ModDeclarationKind::RequiredLauncher, "1.2.3", "Other", 2 },
            { ModDeclarationKind::UnsupportedLauncher, "1.4.0", "Other", 2 },
            { ModDeclarationKind::Exclusive, "true", "Other", 2 },
            { ModDeclarationKind::ForceOverride, "1", "Other", 2 },
            { ModDeclarationKind::IgnoreConflicts, "yes", "Other", 2 },
            { ModDeclarationKind::Main, "true", "Other", 2 },
            { ModDeclarationKind::Framework, "false", "Other", 2 },
            { ModDeclarationKind::RequiredHack, "CustomText", "MobileModLoader", 3 },
            { ModDeclarationKind::OptionalFramework, "FrameworkOpt2", "MobileModLoader", 3 },
            { ModDeclarationKind::RequiredMod, "FromSetting", "Setting", 4 },
            { ModDeclarationKind::RequiredHack, "CustomLimits", "Miscellaneous", 5 },
            { ModDeclarationKind::RequiredHack, "", "Miscellaneous", 5 },
            { ModDeclarationKind::ConflictingMod, "OtherModTwo", "Miscellaneous", 5 }
        };

        const std::vector< ModDeclaration >& declarations = metadata.declarations;
        CHECK_EQ( declarations.size(),
                  sizeof( expected ) / sizeof( expected[ 0 ] ) );
        for( std::size_t i = 0;
             i < declarations.size() &&
             i < sizeof( expected ) / sizeof( expected[ 0 ] );
             ++i )
        {
            const ModDeclaration& declaration = declarations[ i ];
            const ExpectedDeclaration& want = expected[ i ];
            CHECK( declaration.kind == want.kind );
            CHECK_EQ( declaration.value, std::string( want.value ) );
            CHECK_EQ( declaration.section, std::string( want.section ) );
            CHECK_EQ( declaration.sectionIndex, want.sectionIndex );
            CHECK_EQ( declaration.IsMiscellaneousSection(),
                      std::string( want.section ) == "Miscellaneous" );
        }

        // The section-origin helper is case-insensitive and derived, not a
        // stored duplicate field.
        ModDeclaration helper;
        helper.section = "mIsCeLlAnEoUs";
        CHECK( helper.IsMiscellaneousSection() );
        helper.section = "Other";
        CHECK( !helper.IsMiscellaneousSection() );
    }

    void TestDependencyProjectionParity()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=Parity\n"
            "RequiredHack=CustomFiles\n"
            "RequiredHack=\n"
            "OptionalHack=RestoreWaspDestroyDialog\n"
            "RequiredMod=MissingModOne\n"
            "ConflictingMod=OtherModOne\n"
            "SupportedMod=SupportedOne\n"
            "RequiredLauncher=5.0.0\n"
            "[Other]\n"
            "RequiredHack=CustomText\n"
            "OptionalHack=MissingOptional\n"
            "RequiredMod=MissingModTwo\n"
            "ConflictingMod=OtherModTwo\n"
            "ConflictingHack=SomeHack\n"
            "RequiredFramework=FrameworkReq\n"
            "UnknownOther=ignored\n"
            "[MobileModLoader]\n"
            "RequiredMod=FromExtensionSection\n"
            "UnknownExtension=ignored\n"
            "[Setting]\n"
            "Name=Unrelated\n"
            "Type=TickBox\n"
            "RequiredHack=CustomLimits\n" } );
        CHECK( writer.Write( dir + "/parity.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
        manager.SetModsDirectory( dir );
        CHECK( manager.Refresh() );

        const MobileModLoader::ModInfo* info =
            FindModInfo( manager, "parity.lmlm" );
        CHECK( info != NULL );
        if( info != NULL )
        {
            const MobileModLoader::ModCapabilities& caps = info->capabilities;
            const std::vector< MobileModLoader::ModDeclaration >& declarations =
                info->metadata.declarations;

            // Typed vector keeps the empty known declaration, while the
            // legacy projection skips empty values exactly like CollectValues.
            CHECK_EQ( caps.requiredHacks.size(), static_cast< std::size_t >( 3 ) );
            CHECK_EQ( caps.optionalHacks.size(), static_cast< std::size_t >( 2 ) );
            CHECK_EQ( caps.requiredMods.size(), static_cast< std::size_t >( 3 ) );
            CHECK_EQ( caps.conflictingMods.size(), static_cast< std::size_t >( 2 ) );

            const char* const requiredHacks[] = {
                "CustomFiles", "CustomText", "CustomLimits"
            };
            const char* const optionalHacks[] = {
                "RestoreWaspDestroyDialog", "MissingOptional"
            };
            const char* const requiredMods[] = {
                "MissingModOne", "MissingModTwo", "FromExtensionSection"
            };
            const char* const conflictingMods[] = {
                "OtherModOne", "OtherModTwo"
            };
            for( std::size_t i = 0; i < caps.requiredHacks.size() && i < 3; ++i )
            {
                CHECK_EQ( caps.requiredHacks[ i ], std::string( requiredHacks[ i ] ) );
            }
            for( std::size_t i = 0; i < caps.optionalHacks.size() && i < 2; ++i )
            {
                CHECK_EQ( caps.optionalHacks[ i ], std::string( optionalHacks[ i ] ) );
            }
            for( std::size_t i = 0; i < caps.requiredMods.size() && i < 3; ++i )
            {
                CHECK_EQ( caps.requiredMods[ i ], std::string( requiredMods[ i ] ) );
            }
            for( std::size_t i = 0; i < caps.conflictingMods.size() && i < 2; ++i )
            {
                CHECK_EQ( caps.conflictingMods[ i ], std::string( conflictingMods[ i ] ) );
            }

            // Reproduce the projection from the typed vector and compare it
            // against the current ModCapabilities vectors.
            std::vector< std::string > expectedRequired;
            std::vector< std::string > expectedOptional;
            std::vector< std::string > expectedRequiredMods;
            std::vector< std::string > expectedConflicts;
            bool sawEmptyDeclaration = false;
            bool sawMobileRequiredMod = false;
            for( std::size_t i = 0; i < declarations.size(); ++i )
            {
                const MobileModLoader::ModDeclaration& declaration =
                    declarations[ i ];
                if( declaration.value.empty() )
                {
                    sawEmptyDeclaration = true;
                    continue;
                }
                if( declaration.kind == MobileModLoader::ModDeclarationKind::RequiredHack )
                {
                    expectedRequired.push_back( declaration.value );
                }
                else if( declaration.kind == MobileModLoader::ModDeclarationKind::OptionalHack )
                {
                    expectedOptional.push_back( declaration.value );
                }
                else if( declaration.kind == MobileModLoader::ModDeclarationKind::RequiredMod )
                {
                    expectedRequiredMods.push_back( declaration.value );
                    if( declaration.value == "FromExtensionSection" )
                    {
                        sawMobileRequiredMod =
                            declaration.section == "MobileModLoader" &&
                            !declaration.IsMiscellaneousSection();
                    }
                }
                else if( declaration.kind == MobileModLoader::ModDeclarationKind::ConflictingMod )
                {
                    expectedConflicts.push_back( declaration.value );
                }
            }
            CHECK( expectedRequired == caps.requiredHacks );
            CHECK( expectedOptional == caps.optionalHacks );
            CHECK( expectedRequiredMods == caps.requiredMods );
            CHECK( expectedConflicts == caps.conflictingMods );
            CHECK( sawEmptyDeclaration );
            CHECK( sawMobileRequiredMod );
            CHECK( !declarations.empty() );

            // These known declarations are stored but still do not participate
            // in the current evaluation or legacy capability vectors.
            bool sawSupported = false;
            bool sawLauncher = false;
            bool sawConflictingHack = false;
            bool sawRequiredFramework = false;
            for( std::size_t i = 0; i < declarations.size(); ++i )
            {
                const MobileModLoader::ModDeclaration& declaration =
                    declarations[ i ];
                if( declaration.value == "SupportedOne" )
                    sawSupported = declaration.kind ==
                        MobileModLoader::ModDeclarationKind::SupportedMod;
                if( declaration.value == "5.0.0" )
                    sawLauncher = declaration.kind ==
                        MobileModLoader::ModDeclarationKind::RequiredLauncher;
                if( declaration.value == "SomeHack" )
                    sawConflictingHack = declaration.kind ==
                        MobileModLoader::ModDeclarationKind::ConflictingHack;
                if( declaration.value == "FrameworkReq" )
                    sawRequiredFramework = declaration.kind ==
                        MobileModLoader::ModDeclarationKind::RequiredFramework;
            }
            CHECK( sawSupported );
            CHECK( sawLauncher );
            CHECK( sawConflictingHack );
            CHECK( sawRequiredFramework );

            CHECK( caps.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( !caps.compatibilityReason.empty() );
            CHECK( caps.compatibilityReason.find( "falta" ) != std::string::npos );
            CHECK( caps.compatibilityReason.find( "CustomText" ) != std::string::npos );
        }

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestCompatibilityEngineDependencies()
    {
        using namespace MobileModLoader;
        CompatibilityEngine engine;

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            CHECK_EQ( report.mods.size(), static_cast< std::size_t >( 2 ) );
            if( report.mods.size() == 2 )
            {
                CHECK_EQ( report.mods[ 0 ].fileName, std::string( "a.lmlm" ) );
                CHECK_EQ( report.mods[ 1 ].fileName, std::string( "b.lmlm" ) );
            }
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* d = FindEngineDiagnostic(
                    *ra, DiagnosticCode::RequirementSatisfied, "b.lmlm" );
                CHECK( d != NULL );
                if( d != NULL )
                {
                    CHECK( d->severity == DiagnosticSeverity::Info );
                    CHECK_EQ( d->declaringMod, std::string( "a.lmlm" ) );
                    CHECK_EQ( d->path, std::string( "a.lmlm -> b.lmlm" ) );
                    CHECK( d->depth == 0u );
                    CHECK( d->hasDeclaration );
                    CHECK_EQ( d->declaration.value, std::string( "b" ) );
                }
                CHECK( !ra->HasSeverity( DiagnosticSeverity::Error ) );
            }
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( rb != NULL );
            if( rb != NULL )
            {
                CHECK( rb->diagnostics.empty() );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "ghost" );
            const CompatibilityReport report = engine.Evaluate( { a } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* d = FindEngineDiagnostic(
                    *ra, DiagnosticCode::RequirementMissing );
                CHECK( d != NULL );
                if( d != NULL )
                {
                    CHECK( d->severity == DiagnosticSeverity::Error );
                    CHECK_EQ( d->declaringMod, std::string( "a.lmlm" ) );
                    CHECK( d->relatedMod.empty() );
                    CHECK( d->relatedHack.empty() );
                    CHECK_EQ( d->path, std::string( "a.lmlm -> ghost" ) );
                    CHECK( d->depth == 0u );
                    CHECK( d->hasDeclaration );
                    CHECK_EQ( d->declaration.value, std::string( "ghost" ) );
                }
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            CompatibilityInputMod c = MakeEngineMod( "c.lmlm", true, "C" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            AddEngineDeclaration( b, ModDeclarationKind::RequiredMod, "c" );
            const CompatibilityReport report = engine.Evaluate( { c, b, a } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* direct = FindEngineDiagnostic(
                    *ra, DiagnosticCode::RequirementSatisfied, "b.lmlm" );
                const CompatibilityDiagnostic* transitive =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::RequirementSatisfied, "c.lmlm" );
                CHECK( direct != NULL );
                CHECK( transitive != NULL );
                if( transitive != NULL )
                {
                    CHECK_EQ( transitive->declaringMod,
                              std::string( "b.lmlm" ) );
                    CHECK( transitive->depth == 1u );
                    CHECK( transitive->severity == DiagnosticSeverity::Info );
                    CHECK_EQ( transitive->path,
                              std::string( "a.lmlm -> b.lmlm -> c.lmlm" ) );
                    CHECK( transitive->hasDeclaration );
                    CHECK_EQ( transitive->declaration.value,
                              std::string( "c" ) );
                }
                CHECK( !ra->HasSeverity( DiagnosticSeverity::Error ) );
                CHECK( ra->HasSeverity( DiagnosticSeverity::Info ) );
            }
            if( rb != NULL )
            {
                CHECK( FindEngineDiagnostic(
                    *rb, DiagnosticCode::RequirementSatisfied,
                    "c.lmlm" ) != NULL );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            AddEngineDeclaration( b, ModDeclarationKind::RequiredMod, "ghost" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            if( ra != NULL )
            {
                CHECK( FindEngineDiagnostic(
                    *ra, DiagnosticCode::RequirementSatisfied,
                    "b.lmlm" ) != NULL );
                const CompatibilityDiagnostic* missing =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::RequirementMissing );
                CHECK( missing != NULL );
                if( missing != NULL )
                {
                    CHECK( missing->severity == DiagnosticSeverity::Error );
                    CHECK_EQ( missing->declaringMod, std::string( "b.lmlm" ) );
                    CHECK( missing->relatedMod.empty() );
                    CHECK( missing->depth == 1u );
                    CHECK_EQ( missing->path,
                              std::string( "a.lmlm -> b.lmlm -> ghost" ) );
                    CHECK( missing->hasDeclaration );
                    CHECK_EQ( missing->declaration.value,
                              std::string( "ghost" ) );
                }
            }
            if( rb != NULL )
            {
                CHECK( FindEngineDiagnostic(
                    *rb, DiagnosticCode::RequirementMissing ) != NULL );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            AddEngineDeclaration( b, ModDeclarationKind::RequiredMod, "a" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            if( ra != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *ra, DiagnosticCode::DependencyCycle ),
                          static_cast< int >( 1 ) );
                const CompatibilityDiagnostic* cycle =
                    FindEngineDiagnostic( *ra, DiagnosticCode::DependencyCycle );
                CHECK( cycle != NULL );
                if( cycle != NULL )
                {
                    CHECK( cycle->severity == DiagnosticSeverity::Error );
                    CHECK_EQ( cycle->relatedMod, std::string( "b.lmlm" ) );
                    CHECK_EQ( cycle->relatedMods.size(),
                              static_cast< std::size_t >( 2 ) );
                    CHECK_EQ( cycle->path,
                              std::string( "a.lmlm -> b.lmlm -> a.lmlm" ) );
                    CHECK( cycle->hasDeclaration );
                }
                CHECK( ra->HasCode( DiagnosticCode::RequirementSatisfied ) );
            }
            if( rb != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *rb, DiagnosticCode::DependencyCycle ),
                          static_cast< int >( 1 ) );
                CHECK( rb->HasCode( DiagnosticCode::RequirementSatisfied ) );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            CompatibilityInputMod c = MakeEngineMod( "c.lmlm", true, "C" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            AddEngineDeclaration( b, ModDeclarationKind::RequiredMod, "c" );
            AddEngineDeclaration( c, ModDeclarationKind::RequiredMod, "a" );
            const CompatibilityReport report = engine.Evaluate( { a, b, c } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            const ModCompatibilityReport* rc = report.Find( "c.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            CHECK( rc != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* cycle =
                    FindEngineDiagnostic( *ra, DiagnosticCode::DependencyCycle );
                CHECK( cycle != NULL );
                if( cycle != NULL )
                {
                    CHECK_EQ( cycle->relatedMods.size(),
                              static_cast< std::size_t >( 3 ) );
                }
            }
            if( rb != NULL )
            {
                CHECK( FindEngineDiagnostic(
                    *rb, DiagnosticCode::DependencyCycle ) != NULL );
            }
            if( rc != NULL )
            {
                CHECK( FindEngineDiagnostic(
                    *rc, DiagnosticCode::DependencyCycle ) != NULL );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *ra, DiagnosticCode::RequirementSatisfied,
                              "b.lmlm" ),
                          static_cast< int >( 1 ) );
                CHECK_EQ( ra->diagnostics.size(), static_cast< std::size_t >( 1 ) );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod opt = MakeEngineMod( "opt.lmlm", false, "Opt" );
            AddEngineDeclaration( a, ModDeclarationKind::OptionalFramework, "opt" );
            const CompatibilityReport report = engine.Evaluate( { a, opt } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* optional =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::OptionalRequirementMissing,
                        "opt.lmlm" );
                CHECK( optional != NULL );
                if( optional != NULL )
                {
                    CHECK( optional->severity == DiagnosticSeverity::Info );
                    CHECK( optional->optional );
                    CHECK( optional->depth == 0u );
                }
                CHECK( !ra->HasSeverity( DiagnosticSeverity::Error ) );
            }
        }

        {
            CompatibilityInputMod empty =
                MakeEngineMod( "empty.lmlm", true, "Empty" );
            const CompatibilityReport report = engine.Evaluate( { empty } );
            const ModCompatibilityReport* reportEmpty =
                report.Find( "empty.lmlm" );
            CHECK( reportEmpty != NULL );
            if( reportEmpty != NULL )
            {
                CHECK( reportEmpty->diagnostics.empty() );
            }
            CHECK( !report.HasSeverity( DiagnosticSeverity::Error ) );
        }
    }

    void TestCompatibilityEngineHacks()
    {
        using namespace MobileModLoader;
        HackRegistry catalog;
        AddTestHack( catalog, "SupportedHack", CapabilityStatus::Supported );
        AddTestHack( catalog, "PartialHack", CapabilityStatus::Partial );
        AddTestHack( catalog, "UnsupportedHack", CapabilityStatus::Unsupported );
        AddTestHack( catalog, "NotApplicableHack",
                     CapabilityStatus::NotApplicable );
        AddTestHack( catalog, "RootHack", CapabilityStatus::Supported,
                     "MissingChild" );
        AddTestHack( catalog, "CycleA", CapabilityStatus::Supported,
                     "CycleB" );
        AddTestHack( catalog, "CycleB", CapabilityStatus::Supported,
                     "CycleA" );
        CompatibilityEngine engine( catalog );

        {
            CompatibilityInputMod r = MakeEngineMod( "r.lmlm", true, "R" );
            AddEngineDeclaration( r, ModDeclarationKind::RequiredHack,
                                  "SupportedHack" );
            AddEngineDeclaration( r, ModDeclarationKind::RequiredHack,
                                  "PartialHack" );
            AddEngineDeclaration( r, ModDeclarationKind::RequiredHack,
                                  "UnsupportedHack" );
            AddEngineDeclaration( r, ModDeclarationKind::RequiredHack,
                                  "NotApplicableHack" );
            AddEngineDeclaration( r, ModDeclarationKind::RequiredHack,
                                  "MissingHack" );
            const CompatibilityReport report = engine.Evaluate( { r } );
            const ModCompatibilityReport* rr = report.Find( "r.lmlm" );
            CHECK( rr != NULL );
            if( rr != NULL )
            {
                const CompatibilityDiagnostic* supported =
                    FindEngineDiagnostic(
                        *rr, DiagnosticCode::RequirementSatisfied,
                        NULL, "supportedhack" );
                CHECK( supported != NULL );
                if( supported != NULL )
                {
                    CHECK( supported->severity == DiagnosticSeverity::Info );
                    CHECK_EQ( supported->declaration.value,
                              std::string( "SupportedHack" ) );
                    CHECK( supported->depth == 0u );
                }
                const CompatibilityDiagnostic* partial =
                    FindEngineDiagnostic(
                        *rr, DiagnosticCode::RequirementPartiallySatisfied,
                        NULL, "partialhack" );
                CHECK( partial != NULL );
                if( partial != NULL )
                {
                    CHECK( partial->severity == DiagnosticSeverity::Warning );
                }
                const CompatibilityDiagnostic* unsupported =
                    FindEngineDiagnostic(
                        *rr, DiagnosticCode::RequirementUnavailable,
                        NULL, "unsupportedhack" );
                CHECK( unsupported != NULL );
                if( unsupported != NULL )
                {
                    CHECK( unsupported->severity == DiagnosticSeverity::Error );
                }
                const CompatibilityDiagnostic* notApplicable =
                    FindEngineDiagnostic(
                        *rr, DiagnosticCode::RequirementNotApplicable,
                        NULL, "notapplicablehack" );
                CHECK( notApplicable != NULL );
                if( notApplicable != NULL )
                {
                    CHECK( notApplicable->severity ==
                           DiagnosticSeverity::Info );
                }
                const CompatibilityDiagnostic* missing =
                    FindEngineDiagnostic(
                        *rr, DiagnosticCode::RequirementMissing, NULL, "" );
                CHECK( missing != NULL );
                if( missing != NULL )
                {
                    CHECK( missing->severity == DiagnosticSeverity::Error );
                    CHECK( missing->relatedHack.empty() );
                    CHECK_EQ( missing->declaration.value,
                              std::string( "MissingHack" ) );
                }
                CHECK( rr->HasSeverity( DiagnosticSeverity::Info ) );
            }
        }

        {
            CompatibilityInputMod o = MakeEngineMod( "o.lmlm", true, "O" );
            AddEngineDeclaration( o, ModDeclarationKind::OptionalHack,
                                  "SupportedHack" );
            AddEngineDeclaration( o, ModDeclarationKind::OptionalHack,
                                  "PartialHack" );
            AddEngineDeclaration( o, ModDeclarationKind::OptionalHack,
                                  "UnsupportedHack" );
            AddEngineDeclaration( o, ModDeclarationKind::OptionalHack,
                                  "NotApplicableHack" );
            AddEngineDeclaration( o, ModDeclarationKind::OptionalHack,
                                  "MissingOptional" );
            const CompatibilityReport report = engine.Evaluate( { o } );
            const ModCompatibilityReport* ro = report.Find( "o.lmlm" );
            CHECK( ro != NULL );
            if( ro != NULL )
            {
                const CompatibilityDiagnostic* partial =
                    FindEngineDiagnostic(
                        *ro, DiagnosticCode::RequirementPartiallySatisfied,
                        NULL, "partialhack" );
                CHECK( partial != NULL );
                if( partial != NULL )
                {
                    CHECK( partial->optional );
                    CHECK( partial->severity == DiagnosticSeverity::Info );
                }
                const CompatibilityDiagnostic* unsupported =
                    FindEngineDiagnostic(
                        *ro, DiagnosticCode::OptionalRequirementMissing,
                        NULL, "unsupportedhack" );
                CHECK( unsupported != NULL );
                if( unsupported != NULL )
                {
                    CHECK( unsupported->optional );
                    CHECK( unsupported->severity ==
                           DiagnosticSeverity::Info );
                }
                const CompatibilityDiagnostic* missing =
                    FindEngineDiagnostic(
                        *ro, DiagnosticCode::OptionalRequirementMissing,
                        NULL, "" );
                CHECK( missing != NULL );
                if( missing != NULL )
                {
                    CHECK( missing->optional );
                    CHECK( missing->severity == DiagnosticSeverity::Info );
                    CHECK_EQ( missing->declaration.value,
                              std::string( "MissingOptional" ) );
                }
                CHECK( FindEngineDiagnostic(
                    *ro, DiagnosticCode::RequirementSatisfied,
                    NULL, "supportedhack" ) != NULL );
                CHECK( FindEngineDiagnostic(
                    *ro, DiagnosticCode::RequirementNotApplicable,
                    NULL, "notapplicablehack" ) != NULL );
                CHECK( !ro->HasSeverity( DiagnosticSeverity::Error ) );
                CHECK( !ro->HasSeverity( DiagnosticSeverity::Warning ) );
                CHECK( ro->HasSeverity( DiagnosticSeverity::Info ) );
            }
        }

        {
            CompatibilityInputMod t = MakeEngineMod( "t.lmlm", true, "T" );
            AddEngineDeclaration( t, ModDeclarationKind::RequiredHack,
                                  "RootHack" );
            const CompatibilityReport report = engine.Evaluate( { t } );
            const ModCompatibilityReport* rt = report.Find( "t.lmlm" );
            CHECK( rt != NULL );
            if( rt != NULL )
            {
                const CompatibilityDiagnostic* root =
                    FindEngineDiagnostic(
                        *rt, DiagnosticCode::RequirementSatisfied,
                        NULL, "roothack" );
                CHECK( root != NULL );
                if( root != NULL )
                {
                    CHECK( root->depth == 0u );
                    CHECK_EQ( root->declaration.value,
                              std::string( "RootHack" ) );
                }
                const CompatibilityDiagnostic* child =
                    FindEngineDiagnostic(
                        *rt, DiagnosticCode::RequirementMissing );
                CHECK( child != NULL );
                if( child != NULL )
                {
                    CHECK( child->severity == DiagnosticSeverity::Error );
                    CHECK( child->relatedHack.empty() );
                    CHECK( child->depth == 1u );
                    CHECK_EQ( child->path,
                              std::string(
                                  "t.lmlm -> roothack -> missingchild" ) );
                    CHECK_EQ( child->declaration.value,
                              std::string( "RootHack" ) );
                }
            }
        }

        {
            CompatibilityInputMod c = MakeEngineMod( "c.lmlm", true, "C" );
            AddEngineDeclaration( c, ModDeclarationKind::RequiredHack,
                                  "CycleA" );
            const CompatibilityReport report = engine.Evaluate( { c } );
            const ModCompatibilityReport* rc = report.Find( "c.lmlm" );
            CHECK( rc != NULL );
            if( rc != NULL )
            {
                const CompatibilityDiagnostic* cycle =
                    FindEngineDiagnostic(
                        *rc, DiagnosticCode::DependencyCycle );
                CHECK( cycle != NULL );
                if( cycle != NULL )
                {
                    CHECK( cycle->severity == DiagnosticSeverity::Error );
                    CHECK_EQ( cycle->declaration.value,
                              std::string( "CycleA" ) );
                    CHECK( cycle->path.find( "cyclea" ) != std::string::npos );
                    CHECK( cycle->path.find( "cycleb" ) != std::string::npos );
                }
            }
        }
    }

    void TestCompatibilityEngineConflicts()
    {
        using namespace MobileModLoader;
        CompatibilityEngine engine;

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod, "b" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            if( ra != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *ra, DiagnosticCode::ModConflict, "b.lmlm" ),
                          static_cast< int >( 1 ) );
                const CompatibilityDiagnostic* conflict =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::ModConflict, "b.lmlm" );
                CHECK( conflict != NULL );
                if( conflict != NULL )
                {
                    CHECK( conflict->severity == DiagnosticSeverity::Warning );
                    CHECK_EQ( conflict->declaringMod, std::string( "a.lmlm" ) );
                    CHECK( conflict->hasDeclaration );
                    CHECK_EQ( conflict->declaration.value,
                              std::string( "b" ) );
                }
            }
            if( rb != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *rb, DiagnosticCode::ModConflict, "a.lmlm" ),
                          static_cast< int >( 1 ) );
                const CompatibilityDiagnostic* conflict =
                    FindEngineDiagnostic(
                        *rb, DiagnosticCode::ModConflict, "a.lmlm" );
                CHECK( conflict != NULL );
                if( conflict != NULL )
                {
                    CHECK_EQ( conflict->declaringMod, std::string( "a.lmlm" ) );
                    CHECK( conflict->hasDeclaration );
                    CHECK_EQ( conflict->declaration.value,
                              std::string( "b" ) );
                }
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod, "b" );
            AddEngineDeclaration( b, ModDeclarationKind::ConflictingMod, "a" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            const ModCompatibilityReport* rb = report.Find( "b.lmlm" );
            CHECK( ra != NULL );
            CHECK( rb != NULL );
            if( ra != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *ra, DiagnosticCode::ModConflict, "b.lmlm" ),
                          static_cast< int >( 1 ) );
                const CompatibilityDiagnostic* conflict =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::ModConflict, "b.lmlm" );
                CHECK( conflict != NULL );
                if( conflict != NULL )
                {
                    CHECK_EQ( conflict->declaringMod, std::string( "a.lmlm" ) );
                    CHECK_EQ( conflict->declaration.value,
                              std::string( "b" ) );
                }
            }
            if( rb != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *rb, DiagnosticCode::ModConflict, "a.lmlm" ),
                          static_cast< int >( 1 ) );
                const CompatibilityDiagnostic* conflict =
                    FindEngineDiagnostic(
                        *rb, DiagnosticCode::ModConflict, "a.lmlm" );
                CHECK( conflict != NULL );
                if( conflict != NULL )
                {
                    CHECK_EQ( conflict->declaringMod, std::string( "b.lmlm" ) );
                    CHECK_EQ( conflict->declaration.value,
                              std::string( "a" ) );
                }
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod b = MakeEngineMod( "b.lmlm", false, "B" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod, "b" );
            const CompatibilityReport report = engine.Evaluate( { a, b } );
            CHECK( !report.HasCode( DiagnosticCode::ModConflict ) );
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod,
                                  "NoSuchMod" );
            const CompatibilityReport report = engine.Evaluate( { a } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* missing =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::ConflictReferenceMissing );
                CHECK( missing != NULL );
                if( missing != NULL )
                {
                    CHECK( missing->severity == DiagnosticSeverity::Warning );
                    CHECK( missing->relatedMod.empty() );
                    CHECK_EQ( missing->declaration.value,
                              std::string( "NoSuchMod" ) );
                }
            }
        }

        {
            HackRegistry catalog;
            AddTestHack( catalog, "SupportedHack",
                         CapabilityStatus::Supported );
            CompatibilityEngine hackEngine( catalog );
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingHack,
                                  "SupportedHack" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingHack,
                                  "MissingHack" );
            const CompatibilityReport report = hackEngine.Evaluate( { a } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* conflict =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::HackConflict,
                        NULL, "supportedhack" );
                CHECK( conflict != NULL );
                if( conflict != NULL )
                {
                    CHECK( conflict->severity == DiagnosticSeverity::Warning );
                    CHECK_EQ( conflict->declaration.value,
                              std::string( "SupportedHack" ) );
                }
                const CompatibilityDiagnostic* missing =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::ConflictReferenceMissing,
                        NULL, "" );
                CHECK( missing != NULL );
                if( missing != NULL )
                {
                    CHECK( missing->severity == DiagnosticSeverity::Warning );
                    CHECK( missing->relatedHack.empty() );
                    CHECK_EQ( missing->declaration.value,
                              std::string( "MissingHack" ) );
                }
            }
        }
    }

    void TestCompatibilityEngineAmbiguityAndUnknown()
    {
        using namespace MobileModLoader;
        CompatibilityEngine engine;

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod dup1 =
                MakeEngineMod( "dup1.lmlm", true, "Dup" );
            CompatibilityInputMod dup2 =
                MakeEngineMod( "dup2.lmlm", true, "Dup" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "Dup" );
            const CompatibilityReport report =
                engine.Evaluate( { a, dup1, dup2 } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* ambiguous =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::RequirementAmbiguous );
                CHECK( ambiguous != NULL );
                if( ambiguous != NULL )
                {
                    CHECK( ambiguous->severity == DiagnosticSeverity::Error );
                    CHECK( ambiguous->relatedMod.empty() );
                    CHECK_EQ( ambiguous->relatedMods.size(),
                              static_cast< std::size_t >( 2 ) );
                    if( ambiguous->relatedMods.size() == 2 )
                    {
                        CHECK_EQ( ambiguous->relatedMods[ 0 ],
                                  std::string( "dup1.lmlm" ) );
                        CHECK_EQ( ambiguous->relatedMods[ 1 ],
                                  std::string( "dup2.lmlm" ) );
                    }
                    CHECK( ambiguous->hasDeclaration );
                    CHECK_EQ( ambiguous->declaration.value,
                              std::string( "Dup" ) );
                }
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredMod,
                                  "ghostmod" );
            AddEngineDeclaration( a, ModDeclarationKind::RequiredHack,
                                  "ghosthack" );
            const CompatibilityReport report = engine.Evaluate( { a } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                CHECK_EQ( CountEngineDiagnostics(
                              *ra, DiagnosticCode::RequirementMissing ),
                          static_cast< int >( 2 ) );
                bool sawModToken = false;
                bool sawHackToken = false;
                for( std::size_t i = 0; i < ra->diagnostics.size(); ++i )
                {
                    const CompatibilityDiagnostic& diagnostic =
                        ra->diagnostics[ i ];
                    if( diagnostic.code != DiagnosticCode::RequirementMissing )
                    {
                        continue;
                    }
                    if( diagnostic.declaration.value == "ghostmod" &&
                        diagnostic.relatedMod.empty() &&
                        diagnostic.relatedHack.empty() )
                    {
                        sawModToken = true;
                    }
                    if( diagnostic.declaration.value == "ghosthack" &&
                        diagnostic.relatedMod.empty() &&
                        diagnostic.relatedHack.empty() )
                    {
                        sawHackToken = true;
                    }
                }
                CHECK( sawModToken );
                CHECK( sawHackToken );
            }
        }

        {
            CompatibilityInputMod u = MakeEngineMod( "u.lmlm", true, "U" );
            AddEngineDeclaration( u, ModDeclarationKind::SupportedMod,
                                  "SomeMod" );
            AddEngineDeclaration( u, ModDeclarationKind::RequiredLauncher,
                                  "1.0.0" );
            AddEngineDeclaration( u, ModDeclarationKind::UnsupportedLauncher,
                                  "2.0.0" );
            AddEngineDeclaration( u, ModDeclarationKind::Exclusive, "1" );
            AddEngineDeclaration( u, ModDeclarationKind::ForceOverride, "1" );
            AddEngineDeclaration( u, ModDeclarationKind::IgnoreConflicts, "1" );
            AddEngineDeclaration( u, ModDeclarationKind::Main, "1" );
            AddEngineDeclaration( u, ModDeclarationKind::Framework, "1" );
            const CompatibilityReport report = engine.Evaluate( { u } );
            const ModCompatibilityReport* ru = report.Find( "u.lmlm" );
            CHECK( ru != NULL );
            if( ru != NULL )
            {
                CHECK( ru->diagnostics.empty() );
            }
        }

        {
            CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
            CompatibilityInputMod dup1 =
                MakeEngineMod( "dup1.lmlm", true, "Dup" );
            CompatibilityInputMod dup2 =
                MakeEngineMod( "dup2.lmlm", true, "Dup" );
            AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod,
                                  "Dup" );
            const CompatibilityReport report =
                engine.Evaluate( { a, dup1, dup2 } );
            const ModCompatibilityReport* ra = report.Find( "a.lmlm" );
            CHECK( ra != NULL );
            if( ra != NULL )
            {
                const CompatibilityDiagnostic* ambiguous =
                    FindEngineDiagnostic(
                        *ra, DiagnosticCode::ConflictReferenceAmbiguous );
                CHECK( ambiguous != NULL );
                if( ambiguous != NULL )
                {
                    CHECK( ambiguous->severity == DiagnosticSeverity::Warning );
                    CHECK_EQ( ambiguous->relatedMods.size(),
                              static_cast< std::size_t >( 2 ) );
                }
                CHECK( !ra->HasCode( DiagnosticCode::ModConflict ) );
            }
        }
    }

    void TestCompatibilityEngineOrderAndPurity()
    {
        using namespace MobileModLoader;
        HackRegistry catalog;
        AddTestHack( catalog, "PartialHack", CapabilityStatus::Partial );
        AddTestHack( catalog, "UnsupportedHack",
                     CapabilityStatus::Unsupported );
        CompatibilityEngine engine( catalog );

        CompatibilityInputMod a = MakeEngineMod( "a.lmlm", true, "A" );
        CompatibilityInputMod b = MakeEngineMod( "b.lmlm", true, "B" );
        CompatibilityInputMod c = MakeEngineMod( "c.lmlm", true, "C" );
        CompatibilityInputMod d = MakeEngineMod( "d.lmlm", true, "D" );
        CompatibilityInputMod e = MakeEngineMod( "e.lmlm", false, "E" );
        AddEngineDeclaration( a, ModDeclarationKind::RequiredMod, "b" );
        AddEngineDeclaration( a, ModDeclarationKind::ConflictingMod, "d" );
        AddEngineDeclaration( a, ModDeclarationKind::ConflictingHack,
                              "PartialHack" );
        AddEngineDeclaration( a, ModDeclarationKind::OptionalHack,
                              "MissingOptional" );
        AddEngineDeclaration( b, ModDeclarationKind::RequiredMod, "c" );
        AddEngineDeclaration( b, ModDeclarationKind::RequiredHack,
                              "PartialHack" );
        AddEngineDeclaration( c, ModDeclarationKind::RequiredMod, "a" );
        AddEngineDeclaration( d, ModDeclarationKind::ConflictingHack,
                              "UnsupportedHack" );

        std::vector< CompatibilityInputMod > forward = { a, b, c, d, e };
        std::vector< CompatibilityInputMod > reversed = { e, d, c, b, a };
        const std::vector< CompatibilityInputMod > original = forward;

        const CompatibilityReport forwardReport = engine.Evaluate( forward );
        const CompatibilityReport reversedReport = engine.Evaluate( reversed );

        CHECK_EQ( forward.size(), original.size() );
        for( std::size_t i = 0;
             i < forward.size() && i < original.size(); ++i )
        {
            CHECK_EQ( forward[ i ].fileName, original[ i ].fileName );
            CHECK_EQ( forward[ i ].enabled, original[ i ].enabled );
            CHECK_EQ( forward[ i ].valid, original[ i ].valid );
            CHECK_EQ( forward[ i ].metadata.internalName,
                      original[ i ].metadata.internalName );
            CHECK_EQ( forward[ i ].metadata.declarations.size(),
                      original[ i ].metadata.declarations.size() );
            for( std::size_t j = 0;
                 j < forward[ i ].metadata.declarations.size() &&
                 j < original[ i ].metadata.declarations.size(); ++j )
            {
                const ModDeclaration& current =
                    forward[ i ].metadata.declarations[ j ];
                const ModDeclaration& before =
                    original[ i ].metadata.declarations[ j ];
                CHECK( current.kind == before.kind );
                CHECK_EQ( current.value, before.value );
                CHECK_EQ( current.section, before.section );
                CHECK_EQ( current.sectionIndex, before.sectionIndex );
            }
        }

        CHECK_EQ( forwardReport.mods.size(),
                  reversedReport.mods.size() );
        CHECK_EQ( forwardReport.mods.size(), static_cast< std::size_t >( 5 ) );
        if( forwardReport.mods.size() == 5 )
        {
            CHECK_EQ( forwardReport.mods[ 0 ].fileName,
                      std::string( "a.lmlm" ) );
            CHECK_EQ( forwardReport.mods[ 4 ].fileName,
                      std::string( "e.lmlm" ) );
        }
        for( std::size_t i = 0; i < forwardReport.mods.size(); ++i )
        {
            const ModCompatibilityReport* reverseMod =
                reversedReport.Find( forwardReport.mods[ i ].fileName );
            CHECK( reverseMod != NULL );
            if( reverseMod != NULL )
            {
                CHECK_EQ( EngineReportSignature( forwardReport.mods[ i ] ),
                          EngineReportSignature( *reverseMod ) );
            }
        }

        const ModCompatibilityReport* ra = forwardReport.Find( "a.lmlm" );
        CHECK( ra != NULL );
        if( ra != NULL )
        {
            CHECK( ra->HasSeverity( DiagnosticSeverity::Info ) );
            CHECK( ra->HasSeverity( DiagnosticSeverity::Warning ) );
            CHECK( ra->HasSeverity( DiagnosticSeverity::Error ) );
            CHECK( ra->HasCode( DiagnosticCode::DependencyCycle ) );
            CHECK( ra->HasCode( DiagnosticCode::ModConflict ) );
            CHECK( ra->HasCode( DiagnosticCode::HackConflict ) );
            CHECK( ra->HasCode( DiagnosticCode::OptionalRequirementMissing ) );
        }
        const ModCompatibilityReport* re = forwardReport.Find( "e.lmlm" );
        CHECK( re != NULL );
        if( re != NULL )
        {
            CHECK( re->diagnostics.empty() );
        }
    }

    const MobileModLoader::ContentFinding* FindContentFinding(
        const MobileModLoader::ModContent& content,
        MobileModLoader::ContentFindingCode code,
        const char* path = NULL )
    {
        for( std::size_t i = 0; i < content.findings.size(); ++i )
        {
            const MobileModLoader::ContentFinding& finding =
                content.findings[ i ];
            if( finding.code != code )
            {
                continue;
            }
            if( path != NULL && finding.path != std::string( path ) )
            {
                continue;
            }
            return &finding;
        }
        return NULL;
    }

    void TestContentRootRules()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Roots\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/a.p3d", "a" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/extra.txt", "extra" } );
        files.push_back( ArchiveFile{ "Resources/lib/x.lua", "lua" } );
        files.push_back( ArchiveFile{ "CustomText/English.ini",
            "[CustomText]\nK=V\n" } );
        files.push_back( ArchiveFile{ "CustomText.ini",
            "[CustomText]\nK=V\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathHandlers]\nart\\ok.p3d=Resources/lib/x.lua\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.lua", "print('init')" } );
        files.push_back( ArchiveFile{ "CustomHack.ini",
            "[X]\nKey=Value\n" } );
        files.push_back( ArchiveFile{ "PerLevelCoinCount.ini",
            "[X]\nKey=Value\n" } );
        files.push_back( ArchiveFile{ "CustomTriggerActions.ini",
            "[X]\nKey=Value\n" } );
        files.push_back( ArchiveFile{ "CustomLicenseScreenTime.ini",
            "[X]\nKey=Value\n" } );
        files.push_back( ArchiveFile{ "Multiplayer.xml", "<root/>" } );
        files.push_back( ArchiveFile{ "Icons/16.png", "icon" } );
        files.push_back( ArchiveFile{ "Data1", "d1" } );
        files.push_back( ArchiveFile{ "Data2", "d2" } );
        CHECK( writer.Write( dir + "/roots.lmlm", files ) );

        ModContent content;
        std::string error;
        CHECK( ModContentLoader::Load(
            MakeModInfo( dir + "/roots.lmlm" ), content, error ) );
        CHECK( !content.protectedMod );
        CHECK( content.hasCustomFilesIni );
        CHECK_EQ( content.files.size(), static_cast< std::size_t >( 2 ) );
        CHECK_EQ( content.additionalFiles, 1u );
        CHECK_EQ( content.resourceFiles, 1u );
        CHECK_EQ( content.customTextFiles.size(),
                  static_cast< std::size_t >( 2 ) );
        CHECK_EQ( content.hackFiles.size(), static_cast< std::size_t >( 5 ) );
        CHECK_EQ( content.pathHandlers.size(), static_cast< std::size_t >( 1 ) );
        CHECK( content.warnings.empty() );
        CHECK( content.findings.empty() );
        CHECK( FindContentFinding( content,
            ContentFindingCode::UnknownRoot ) == NULL );

        RemoveTree( dir );
    }

    void TestUnknownContentRootFinding()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Unknown\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/ok.p3d", "ok" } );
        files.push_back( ArchiveFile{ "CustomFiles.lua", "print('x')" } );
        files.push_back( ArchiveFile{ "Icons/16.png", "icon" } );
        files.push_back( ArchiveFile{ "Docs/readme.txt", "readme" } );
        CHECK( writer.Write( dir + "/unknown.lmlm", files ) );

        ModContent content;
        std::string error;
        CHECK( ModContentLoader::Load(
            MakeModInfo( dir + "/unknown.lmlm" ), content, error ) );
        CHECK_EQ( content.files.size(), static_cast< std::size_t >( 1 ) );
        CHECK( content.warnings.empty() );
        CHECK_EQ( content.findings.size(), static_cast< std::size_t >( 1 ) );
        const ContentFinding* unknown = FindContentFinding(
            content, ContentFindingCode::UnknownRoot, "Docs/readme.txt" );
        CHECK( unknown != NULL );
        if( unknown != NULL )
        {
            CHECK( unknown->severity == ContentFindingSeverity::Warning );
            CHECK( unknown->path == "Docs/readme.txt" );
            CHECK( unknown->message.find( "Docs/readme.txt" ) !=
                   std::string::npos );
        }
        CHECK( FindContentFinding( content, ContentFindingCode::UnknownRoot,
            "Meta.ini" ) == NULL );
        CHECK( FindContentFinding( content, ContentFindingCode::UnknownRoot,
            "CustomFiles.lua" ) == NULL );
        CHECK( FindContentFinding( content, ContentFindingCode::UnknownRoot,
            "Icons/16.png" ) == NULL );

        RemoveTree( dir );
    }

    void TestContentFindingLegacyWarnings()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        LspaWriter writer;

        {
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=Warnings\n" } );
            files.push_back( ArchiveFile{ "CustomFiles/../evil.p3d", "evil" } );
            files.push_back( ArchiveFile{ "CustomFiles/art/dup.p3d", "one" } );
            files.push_back( ArchiveFile{ "CustomFiles/art/dup.p3d", "two" } );
            files.push_back( ArchiveFile{ "CustomFiles.ini",
                "[PathHandlers]\n"
                "..\\evil.p3d=Resources/x.lua\n"
                "art\\ok.p3d=Resources/x.lua\n" } );
            CHECK( writer.Write( dir + "/warnings.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/warnings.lmlm" ), content, error ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 3 ) );
            bool sawUnsafeArchive = false;
            bool sawDuplicate = false;
            bool sawUnsafeHandler = false;
            for( std::size_t i = 0; i < content.warnings.size(); ++i )
            {
                const std::string& warning = content.warnings[ i ];
                if( warning.find( "unsafe archive path ignored: "
                                   "CustomFiles/../evil.p3d" ) !=
                    std::string::npos )
                    sawUnsafeArchive = true;
                if( warning.find( "duplicate mod path ignored: "
                                   "art/dup.p3d" ) != std::string::npos )
                    sawDuplicate = true;
                if( warning.find( "unsafe CustomFiles.ini path ignored: "
                                   "..\\evil.p3d" ) != std::string::npos )
                    sawUnsafeHandler = true;
            }
            CHECK( sawUnsafeArchive );
            CHECK( sawDuplicate );
            CHECK( sawUnsafeHandler );
            const ContentFinding* finding = FindContentFinding(
                content, ContentFindingCode::UnsafeArchivePath,
                "CustomFiles/../evil.p3d" );
            CHECK( finding != NULL );
            if( finding != NULL )
            {
                CHECK( finding->severity == ContentFindingSeverity::Warning );
            }
            finding = FindContentFinding( content,
                ContentFindingCode::DuplicateModPath, "art/dup.p3d" );
            CHECK( finding != NULL );
            finding = FindContentFinding(
                content, ContentFindingCode::UnsafeCustomFilesHandler,
                "CustomFiles.ini" );
            CHECK( finding != NULL );
        }

        {
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=Redirect\n" } );
            files.push_back( ArchiveFile{ "CustomFiles.ini",
                "[PathRedirections]\n"
                "..\\evil=CustomFiles/art/x.p3d\n" } );
            CHECK( writer.Write( dir + "/redirect.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/redirect.lmlm" ), content, error ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.warnings[ 0 ].find(
                "unsafe CustomFiles.ini redirect ignored: ..\\evil" ) !=
                std::string::npos );
            CHECK( FindContentFinding( content,
                ContentFindingCode::UnsafeCustomFilesRedirect,
                "CustomFiles.ini" ) != NULL );
        }

        {
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=CustomTextLimit\n" } );
            for( int i = 0; i < 17; ++i )
            {
                files.push_back( ArchiveFile{
                    "CustomText/f" + std::to_string( i ) + ".ini",
                    "[CustomText]\nK=V\n" } );
            }
            CHECK( writer.Write( dir + "/ct_limit.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/ct_limit.lmlm" ), content, error ) );
            CHECK_EQ( content.customTextFiles.size(),
                      static_cast< std::size_t >( 16 ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.warnings[ 0 ].find(
                "too many CustomText files; ignored: CustomText/f16.ini" ) !=
                std::string::npos );
            const ContentFinding* finding = FindContentFinding(
                content, ContentFindingCode::CustomTextLimit,
                "CustomText/f16.ini" );
            CHECK( finding != NULL );
            if( finding != NULL )
            {
                CHECK( finding->severity == ContentFindingSeverity::Warning );
            }
        }

        {
            const std::string big( 1024u * 1024u + 1u, 'x' );
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=CustomTextLarge\n" } );
            files.push_back( ArchiveFile{ "CustomText/Big.ini", big } );
            CHECK( writer.Write( dir + "/ct_large.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/ct_large.lmlm" ), content, error ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.warnings[ 0 ].find(
                "CustomText file is too large (limit 1 MiB): CustomText/Big.ini" ) !=
                std::string::npos );
            CHECK( FindContentFinding( content,
                ContentFindingCode::CustomTextTooLarge,
                "CustomText/Big.ini" ) != NULL );
        }

        {
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=HackFiles\n" } );
            for( int i = 0; i < 65; ++i )
            {
                files.push_back( ArchiveFile{
                    "Hack" + std::to_string( i ) + ".ini",
                    "[X]\nKey=Value\n" } );
            }
            CHECK( writer.Write( dir + "/hack_limit.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/hack_limit.lmlm" ), content, error ) );
            CHECK_EQ( content.hackFiles.size(),
                      static_cast< std::size_t >( 64 ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.warnings[ 0 ].find(
                "too many hack INI files; ignored: Hack64.ini" ) !=
                std::string::npos );
            CHECK( FindContentFinding( content,
                ContentFindingCode::HackFileLimit, "Hack64.ini" ) != NULL );
        }

        {
            const std::string big( 1024u * 1024u + 1u, 'x' );
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=HackLarge\n" } );
            files.push_back( ArchiveFile{ "BigHack.ini", big } );
            CHECK( writer.Write( dir + "/hack_large.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/hack_large.lmlm" ), content, error ) );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.warnings[ 0 ].find(
                "hack INI is too large (limit 1 MiB): BigHack.ini" ) !=
                std::string::npos );
            CHECK( FindContentFinding( content,
                ContentFindingCode::HackFileTooLarge, "BigHack.ini" ) != NULL );
        }

        {
            const std::string big( 1024u * 1024u + 1u, 'x' );
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=RewardLarge\n" } );
            files.push_back( ArchiveFile{
                "CustomFiles/scripts/missions/rewards.mfk", big } );
            CHECK( writer.Write( dir + "/reward_large.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/reward_large.lmlm" ), content, error ) );
            CHECK( content.rewardScriptInfo.status ==
                   RewardScriptStatus::TooLarge );
            CHECK( content.warnings.size() >= 1u );
            CHECK( FindContentFinding( content,
                ContentFindingCode::RewardScriptTooLarge,
                "CustomFiles/scripts/missions/rewards.mfk" ) != NULL );
        }

        {
            std::vector< ArchiveFile > files;
            files.push_back( ArchiveFile{ "Meta.ini",
                "[Miscellaneous]\nTitle=Protected\n" } );
            files.push_back( ArchiveFile{ "Data1", "d1" } );
            files.push_back( ArchiveFile{ "Data2", "d2" } );
            CHECK( writer.Write( dir + "/protected_findings.lmlm", files ) );
            ModContent content;
            std::string error;
            CHECK( ModContentLoader::Load(
                MakeModInfo( dir + "/protected_findings.lmlm" ), content, error ) );
            CHECK( content.protectedMod );
            CHECK_EQ( content.warnings.size(), static_cast< std::size_t >( 1 ) );
            CHECK( content.files.empty() );
            const ContentFinding* finding = FindContentFinding(
                content, ContentFindingCode::ProtectedArchive,
                ( dir + "/protected_findings.lmlm" ).c_str() );
            CHECK( finding != NULL );
            if( finding != NULL )
            {
                CHECK( finding->severity == ContentFindingSeverity::Error );
            }
        }

        RemoveTree( dir );
    }

    void TestContentFindingSnapshotAndLegacyApis()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Low\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "LOW" } );
        files.push_back( ArchiveFile{ "TestHack.ini",
            "[Section]\nKey=low\nOnlyLow=yes\n" } );
        files.push_back( ArchiveFile{ "Unknown/low.txt", "x" } );
        CHECK( writer.Write( dir + "/low.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=High\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "HIGH" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/onlyhigh.p3d", "H" } );
        files.push_back( ArchiveFile{ "TestHack.ini",
            "[Section]\nKey=high\nOnlyHigh=yes\n" } );
        CHECK( writer.Write( dir + "/high.lmlm", files ) );

        ModManager& manager = ModManager::GetInstance();
        CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
        manager.SetModsDirectory( dir );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "low.lmlm", true ) );
        CHECK( manager.SetModEnabled( "high.lmlm", true ) );
        CHECK( manager.SetLoadOrder( { "low.lmlm", "high.lmlm" } ) );

        ModContentRegistry& registry = ModContentRegistry::GetInstance();
        const RefreshResult refresh = registry.RefreshIfNeeded( manager );
        CHECK( refresh == RefreshResult::Published ||
               refresh == RefreshResult::Unchanged );
        const std::shared_ptr< const VfsSnapshot > snapshot =
            registry.GetSnapshot();
        CHECK( snapshot.get() != NULL );
        if( !snapshot )
        {
            manager.SetModsDirectory( std::string() );
            manager.LoadModSettings( std::string() );
            RemoveTree( dir );
            return;
        }

        const ModContent* lowContent = NULL;
        const ModContent* highContent = NULL;
        const std::vector< ModContent >& contents = snapshot->GetContents();
        for( std::size_t i = 0; i < contents.size(); ++i )
        {
            if( contents[ i ].modFileName == "low.lmlm" )
            {
                lowContent = &contents[ i ];
            }
            else if( contents[ i ].modFileName == "high.lmlm" )
            {
                highContent = &contents[ i ];
            }
        }
        CHECK( lowContent != NULL );
        CHECK( highContent != NULL );
        if( lowContent != NULL )
        {
            CHECK( lowContent->warnings.empty() );
            CHECK_EQ( lowContent->findings.size(),
                      static_cast< std::size_t >( 1 ) );
            CHECK( FindContentFinding( *lowContent,
                ContentFindingCode::UnknownRoot, "Unknown/low.txt" ) != NULL );
        }
        if( highContent != NULL )
        {
            CHECK( highContent->warnings.empty() );
            CHECK( highContent->findings.empty() );
        }

        // Raw VFS conflict facts are unchanged and not turned into content
        // conflict findings.
        CHECK_EQ( snapshot->GetConflicts().size(),
                  static_cast< std::size_t >( 1 ) );
        if( snapshot->GetConflicts().size() == 1 )
        {
            CHECK_EQ( snapshot->GetConflicts()[ 0 ].path,
                      std::string( "art/shared.p3d" ) );
            CHECK_EQ( snapshot->GetConflicts()[ 0 ].candidates.size(),
                      static_cast< std::size_t >( 2 ) );
            CHECK_EQ( snapshot->GetConflicts()[ 0 ].candidates[ 0 ].modFileName,
                      std::string( "high.lmlm" ) );
        }
        VfsFile resolved;
        CHECK( snapshot->Resolve( "art/shared.p3d", resolved ) );
        CHECK_EQ( resolved.modFileName, std::string( "high.lmlm" ) );
        if( lowContent != NULL )
        {
            for( std::size_t i = 0; i < lowContent->findings.size(); ++i )
            {
                CHECK( lowContent->findings[ i ].code !=
                       ContentFindingCode::BlockedContent );
            }
        }

        std::vector< ModHackFileSource > sources;
        CHECK( GetHackFileSources( "TestHack.ini", sources ) );
        CHECK_EQ( sources.size(), static_cast< std::size_t >( 2 ) );
        if( sources.size() == 2 )
        {
            CHECK_EQ( sources[ 0 ].modFileName, std::string( "high.lmlm" ) );
            CHECK_EQ( sources[ 0 ].archiveEntryPath,
                      std::string( "TestHack.ini" ) );
            CHECK( sources[ 0 ].text.find( "Key=high" ) != std::string::npos );
            CHECK_EQ( sources[ 1 ].modFileName, std::string( "low.lmlm" ) );
            CHECK( sources[ 1 ].text.find( "Key=low" ) != std::string::npos );
        }
        std::vector< ModHackFileSource > missingSources;
        CHECK( !GetHackFileSources( "Missing.ini", missingSources ) );
        CHECK( missingSources.empty() );

        // Existing APIs keep their historical winner/flat-merge semantics.
        std::string text;
        CHECK( GetHackFileText( "TestHack.ini", text ) );
        CHECK( text.find( "Key=high" ) != std::string::npos );
        std::vector< ModHackEntry > entries;
        CHECK( GetHackEntries( "TestHack.ini", entries ) );
        CHECK_EQ( entries.size(), static_cast< std::size_t >( 2 ) );
        std::vector< ModHackEntry > merged;
        CHECK( GetMergedHackEntries( "TestHack.ini", merged ) );
        CHECK_EQ( merged.size(), static_cast< std::size_t >( 3 ) );
        bool sawKey = false;
        bool sawOnlyLow = false;
        bool sawOnlyHigh = false;
        for( std::size_t i = 0; i < merged.size(); ++i )
        {
            if( merged[ i ].key == "Key" && merged[ i ].value == "high" )
                sawKey = true;
            if( merged[ i ].key == "OnlyLow" && merged[ i ].value == "yes" )
                sawOnlyLow = true;
            if( merged[ i ].key == "OnlyHigh" && merged[ i ].value == "yes" )
                sawOnlyHigh = true;
        }
        CHECK( sawKey );
        CHECK( sawOnlyLow );
        CHECK( sawOnlyHigh );
        std::string setting;
        CHECK( GetHackSetting( "TestHack.ini", "Section", "Key", setting ) );
        CHECK_EQ( setting, std::string( "high" ) );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestLuaDetection()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=LuaInit\n" },
                  ArchiveFile{ "CustomFiles.lua", "print('init')" } };
        CHECK( writer.Write( dir + "/lua_init.lmlm", files ) );

        // File name case does not matter (archive lookup is case-insensitive).
        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=LuaLower\n" },
                  ArchiveFile{ "customfiles.LUA", "print('init')" } };
        CHECK( writer.Write( dir + "/lua_lower.lmlm", files ) );

        // Section with spaces and mixed case.
        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Handlers\n" },
                  ArchiveFile{ "CustomFiles.ini",
                               "[ pathhandlers ]\nart\\x.p3d=Resources/x.lua\n" } };
        CHECK( writer.Write( dir + "/handlers.lmlm", files ) );

        // Empty section: IniFile only keeps sections with entries, so there
        // is no false positive here.
        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Empty\n" },
                  ArchiveFile{ "CustomFiles.ini", "[PathHandlers]\n" } };
        CHECK( writer.Write( dir + "/empty.lmlm", files ) );

        // CustomFiles.ini in a subfolder is not the launcher's root INI.
        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Sub\n" },
                  ArchiveFile{ "Resources/CustomFiles.ini",
                               "[PathHandlers]\nart\\x.p3d=x.lua\n" } };
        CHECK( writer.Write( dir + "/sub.lmlm", files ) );

        // No Lua at all.
        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Plain\n" },
                  ArchiveFile{ "CustomFiles/art/x.p3d", "X" } };
        CHECK( writer.Write( dir + "/plain.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );

        const auto requiresLua = [ &manager ]( const std::string& fileName ) -> bool {
            for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
            {
                const MobileModLoader::ModInfo& info = manager.GetMods()[ i ];
                if( info.fileName != fileName )
                {
                    continue;
                }
                for( std::size_t j = 0; j < info.capabilities.requiredHacks.size(); ++j )
                {
                    if( MobileModLoader::PathUtils::ToLowerAscii(
                            info.capabilities.requiredHacks[ j ] ) == "luasupport" )
                    {
                        return true;
                    }
                }
                return false;
            }
            return false;
        };

        CHECK( requiresLua( "lua_init.lmlm" ) );
        CHECK( requiresLua( "lua_lower.lmlm" ) );
        CHECK( requiresLua( "handlers.lmlm" ) );
        CHECK( !requiresLua( "empty.lmlm" ) ); // empty section: no false positive
        CHECK( !requiresLua( "sub.lmlm" ) );
        CHECK( !requiresLua( "plain.lmlm" ) );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestPerModNamespace()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files = { ArchiveFile{ "Meta.ini",
                      "[Miscellaneous]\nTitle=Alpha\n"
                      "InternalName=ALPHA\nMain=1\n" },
                  ArchiveFile{ "Resources/lib/shared.txt", "ALPHA" },
                  ArchiveFile{ "Resources/English.ini", "[CustomText]\nA=1\n" },
                  ArchiveFile{ "CustomFiles/art/a.p3d", "A" } };
        CHECK( writer.Write( dir + "/alpha.lmlm", files ) );

        files = { ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Beta\n" },
                  ArchiveFile{ "Resources/lib/shared.txt", "BETA" },
                  ArchiveFile{ "CustomFiles/art/a.p3d", "B" } };
        CHECK( writer.Write( dir + "/beta.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "alpha.lmlm", true ) );
        CHECK( manager.SetModEnabled( "beta.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );

        MobileModLoader::Lua::VfsLuaFileSystem fs( registry.GetSnapshot() );
        std::string contents;
        CHECK( fs.Exists( "/Mods/alpha.lmlm/Meta.ini", true, false ) );
        CHECK( fs.Exists( "/Mods/alpha.lmlm/Resources", false, true ) );
        CHECK( fs.Exists( "/Mods/alpha.lmlm", false, true ) );
        CHECK( fs.ReadFile( "/Mods/alpha.lmlm/Resources/lib/shared.txt", contents ) );
        CHECK_EQ( contents, std::string( "ALPHA" ) );
        // Namespaces are isolated even with identical paths.
        CHECK( fs.ReadFile( "/Mods/beta.lmlm/Resources/lib/shared.txt", contents ) );
        CHECK_EQ( contents, std::string( "BETA" ) );

        // The merged VFS keeps working through the same interface.
        CHECK( fs.ReadFile( "/GameData/art/a.p3d", contents ) );
        CHECK( !contents.empty() );

        // Missing entries, invalid paths and non-mod archives.
        CHECK( !fs.ReadFile( "/Mods/alpha.lmlm/Resources/missing.txt", contents ) );
        CHECK( !fs.ReadFile( "/Mods/alpha.lmlm/../outside.txt", contents ) );
        CHECK( !fs.ReadFile( "/UserData/SavedGames/Save1", contents ) );
        CHECK( !fs.Exists( "/Mods/unknown.lmlm/Meta.ini", true, false ) );
        CHECK( !fs.ReadFile( "/Mods/unknown.lmlm/Meta.ini", contents ) );

        std::vector< std::pair< std::string, bool > > entries;
        CHECK( fs.GetDirectoryEntries( "/Mods/alpha.lmlm/Resources", entries ) );
        bool hasLib = false;
        bool hasEnglish = false;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].first == "lib" && entries[ i ].second )
            {
                hasLib = true;
            }
            if( entries[ i ].first == "English.ini" && !entries[ i ].second )
            {
                hasEnglish = true;
            }
        }
        CHECK( hasLib );
        CHECK( hasEnglish );

        CHECK( fs.GetDirectoryEntries( "/Mods/alpha.lmlm", entries ) );
        bool hasMeta = false;
        bool hasResources = false;
        bool hasCustomFiles = false;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            hasMeta = hasMeta || ( entries[ i ].first == "Meta.ini" && !entries[ i ].second );
            hasResources = hasResources ||
                           ( entries[ i ].first == "Resources" && entries[ i ].second );
            hasCustomFiles = hasCustomFiles ||
                             ( entries[ i ].first == "CustomFiles" && entries[ i ].second );
        }
        CHECK( hasMeta );
        CHECK( hasResources );
        CHECK( hasCustomFiles );

        // InternalName aliases the same mod namespace (used by
        // GetMainMod() + "/Mods/..." paths in HUD/helper scripts).
        CHECK( fs.Exists( "/Mods/ALPHA/Meta.ini", true, false ) );
        CHECK( fs.ReadFile( "/Mods/ALPHA/Resources/lib/shared.txt", contents ) );
        CHECK_EQ( contents, std::string( "ALPHA" ) );
        CHECK( !fs.ReadFile( "/Mods/ALPHA/Resources/missing.txt", contents ) );

        // The context exposes the namespace root and the Main=1 mod.
        MobileModLoader::Lua::MmlLuaModContext context( "alpha.lmlm" );
        CHECK_EQ( context.GetModPath(), std::string( "/Mods/alpha.lmlm" ) );
        CHECK_EQ( context.GetMainMod(), std::string( "ALPHA" ) );

        // Disabled mods leave the namespace and stop being the Main mod.
        CHECK( manager.SetModEnabled( "alpha.lmlm", false ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        MobileModLoader::Lua::VfsLuaFileSystem refreshed( registry.GetSnapshot() );
        CHECK( !refreshed.ReadFile( "/Mods/alpha.lmlm/Meta.ini", contents ) );
        CHECK( !refreshed.ReadFile( "/Mods/ALPHA/Meta.ini", contents ) );
        CHECK( refreshed.ReadFile( "/Mods/beta.lmlm/Meta.ini", contents ) );
        CHECK( context.GetMainMod().empty() );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestHackFileApis()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Low\n" } );
        files.push_back( ArchiveFile{ "BugFixes.ini",
            "[Visual]\nFixCursorPosition=1\nFixSteeringAnimations=0\n"
            "DisabledFix=0\n"
            "[Vehicles]\nNoAirVentAudio=1\n" } );
        files.push_back( ArchiveFile{ "CustomRoadBehaviour.xml",
            "<CustomRoadBehaviour><Level Index=\"0\">"
            "<Road Name=\"Road006\">"
            "<Behaviour Name=\"DisableTrafficGroundSnapping\" Value=\"true\"/>"
            "</Road></Level></CustomRoadBehaviour>" } );
        files.push_back( ArchiveFile{ "CustomDialogueCharacterCodes.ini",
            "[NongenericOutfits]\nboy4=boy2\n"
            "[CharacterCodes]\nsanjay=San\n" } );
        files.push_back( ArchiveFile{ "CustomStatsTotals.ini", std::string() } );
        CHECK( writer.Write( dir + "/low.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=High\n"
            "RequiredHack=DynamicTreeNodeEntityLimits\n"
            "RequiredHack=CustomTriggerActions\n" } );
        files.push_back( ArchiveFile{ "BugFixes.ini",
            "[Visual]\nFixCursorPosition=true\nFixSteeringAnimations=1\n" } );
        files.push_back( ArchiveFile{ "CustomRoadBehaviour.xml",
            "<CustomRoadBehaviour><Level Index=\"1\">"
            "<Road Name=\"Road006\">"
            "<Behaviour Name=\"DisableTrafficGroundSnapping\" Value=\"true\"/>"
            "</Road></Level></CustomRoadBehaviour>" } );
        // Same additive hack file as low.lmlm: some keys overlap (must be
        // overridden by high) and others exist only in one mod (must survive).
        files.push_back( ArchiveFile{ "CustomDialogueCharacterCodes.ini",
            "[NongenericOutfits]\nh_nac3=homer\nboy4=boy1\n"
            "[CharacterCodes]\nsanjay=San2\nnewcode=New\n" } );
        files.push_back( ArchiveFile{ "CustomTrafficSupport.xml",
            "<CustomTrafficSupport>\n"
            "  <DynamicTraffic Type=\"Slots\" />\n"
            "  <AllocatedCars Amount=\"25\" />\n"
            "  <MaxTraffic Amount=\"25\" />\n"
            "  <MaxTrafficOnFoot Amount=\"25\" />\n"
            "</CustomTrafficSupport>" } );
        files.push_back( ArchiveFile{ "CustomAudioSupport.xml",
            "<CustomAudioSupport MusicSamplingRate=\"24000\">\n"
            "  <Interior Name=\"KwikEMart\" MusicEventIndex=\"20\"/>\n"
            "  <Level Number=\"1\" StartAmbienceEventIndex=\"9\">\n"
            "    <Mission Index=\"0\" StartAmbienceEventIndex=\"6\" />\n"
            "  </Level>\n"
            "</CustomAudioSupport>" } );
        files.push_back( ArchiveFile{ "CustomLimits.ini",
            "[Scripting]\nArgumentLengthLimit=127\n"
            "[Cars]\nSkidMarkLimit=100\nHuskLimit=10\n"
            "[Roads]\nRoadLimit=600\n" } );
        files.push_back( ArchiveFile{ "CustomInteriorSupport.ini",
            "[Interior]\nName=moe1\nShapeType=Sphere\n"
            "X=800.0\nY=-20.0\nZ=-200.0\nRadius=24.0\n"
            "Level=1\nLevel=2\nMirrorWX=1609.5\nResetAmbientCharacter=moe\n"
            "[Interior]\nName=bartroom\nShapeType=Sphere\n"
            "X=700.0\nY=-20.0\nZ=-250.0\nRadius=24.0\n"
            "Level=1\nMirrorWX=-0.05\nMirrorZZ=-1.0\n" } );
        files.push_back( ArchiveFile{ "CustomTriggerActions.ini",
            "[Action]\nName=ChangeTrafficL1\nType=ChangeTrafficGroup\nValue=0\n"
            "[Condition]\nName=IsInL1Area\nType=IsPlayer\n"
            "[Trigger]\nName=L1Area\nLocatorType=13\n"
            "LocatorName=Z2G1a\nLocatorName=Z3G3b\n"
            "[CustomTriggerAction]\nTrigger=L1Area\n"
            "Action=ChangeTrafficL1\nCondition=IsInL1Area\n" } );
        files.push_back( ArchiveFile{ "CustomText/English.ini",
            "[CustomText]\nGLOBAL_KEY=global\nLEVEL_KEY=global-level\nMISSION_KEY=global-mission\n"
            "[CustomTextL1]\nLEVEL_KEY=level-one\nMISSION_KEY=level-one\n"
            "[CustomTextL1M2]\nMISSION_KEY=level-one-mission-two\n"
            "MISSION_OBJECTIVE_40=GET AWAY FROM LOU\n"
            "[CustomTextL4M5]\nMISSION_OBJECTIVE_178=GET AWAY FROM THE BLACK CAR\n" } );
        files.push_back( ArchiveFile{ "CustomCarSupport.ini",
            "[FakeWheel]\nName=fakewheel_1\nCopyRotation=3\n"
            "CopySuspension=2\nCopySuspension=3\nCopySkidMarks=1\n"
            "Joint=w4\nSteeringMultiplier=0.45\n"
            "[FakeWheel]\nName=HiddenCarsSuspension0\nJoint=s0\nCopySuspension=0\n"
            "[rocke_v]\nIndex=80\nNoHusk=0\nHusk=rocke_H\n"
            "FakeWheel=fakewheel_1\nFakeWheel=HiddenCarsSuspension0\n"
            "RearSkidMarkWidthMultiplier=1.4\nFrontSkidMarkWidthMultiplier=1.4\n"
            "[rocke_H]\nIndex=102\nIsHusk=1\nNoBumperCam=1\n"
            "RearWheelSparks=1\nNoSkidMarks=1\n" } );
        CHECK( writer.Write( dir + "/high.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "low.lmlm", true ) );
        CHECK( manager.SetModEnabled( "high.lmlm", true ) );
        CHECK( manager.SetLoadOrder( { "low.lmlm", "high.lmlm" } ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );

        // XML root hack files are read as hack files now.
        std::string xml;
        CHECK( MobileModLoader::GetHackFileText( "CustomTrafficSupport.xml", xml ) );
        CHECK( xml.find( "AllocatedCars" ) != std::string::npos );
        CHECK( xml.find( "MaxTrafficOnFoot" ) != std::string::npos );
        CHECK( MobileModLoader::GetHackFileText( "CustomAudioSupport.xml", xml ) );
        CHECK( xml.find( "MusicSamplingRate" ) != std::string::npos );
        CHECK( xml.find( "StartAmbienceEventIndex" ) != std::string::npos );
        CHECK( MobileModLoader::GetHackFileText( "customtrafficsupport.XML", xml ) );
        CHECK( !MobileModLoader::GetHackFileText( "Missing.xml", xml ) );

        // Highest-priority mod file wins as a whole.
        CHECK( MobileModLoader::GetHackFileText( "CustomRoadBehaviour.xml", xml ) );
        CHECK( xml.find( "Index=\"1\"" ) != std::string::npos );
        CHECK( xml.find( "Index=\"0\"" ) == std::string::npos );

        bool flag = false;
        CHECK( MobileModLoader::GetHackSettingBool( "BugFixes.ini", "Visual",
                                                    "FixSteeringAnimations", flag ) );
        CHECK( flag );
        CHECK( MobileModLoader::GetHackSettingBool( "BugFixes.ini", "Visual",
                                                    "FixCursorPosition", flag ) );
        CHECK( flag );
        CHECK( MobileModLoader::GetHackSettingBool( "BugFixes.ini", "Visual",
                                                    "DisabledFix", flag ) );
        CHECK( !flag );
        // Missing keys fall through to lower-priority mods (existing
        // GetHackSetting semantics).
        CHECK( MobileModLoader::GetHackSettingBool( "BugFixes.ini", "Vehicles",
                                                    "NoAirVentAudio", flag ) );
        CHECK( flag );

        std::vector< MobileModLoader::ModHackEntry > entries;
        CHECK( MobileModLoader::GetHackEntries(
            "CustomDialogueCharacterCodes.ini", entries ) );
        CHECK_EQ( entries.size(), static_cast< std::size_t >( 4 ) );
        if( entries.size() == 4 )
        {
            CHECK_EQ( entries[ 0 ].section, std::string( "NongenericOutfits" ) );
            CHECK_EQ( entries[ 0 ].key, std::string( "h_nac3" ) );
            CHECK_EQ( entries[ 0 ].value, std::string( "homer" ) );
            CHECK_EQ( entries[ 1 ].key, std::string( "boy4" ) );
            CHECK_EQ( entries[ 1 ].value, std::string( "boy1" ) );
            CHECK_EQ( entries[ 2 ].value, std::string( "San2" ) );
            CHECK_EQ( entries[ 3 ].value, std::string( "New" ) );
        }

        // Additive INI files merge across enabled mods: the higher-priority
        // mod overrides duplicate keys without dropping keys only present in
        // the lower-priority mod (FCM + More Costumes share this file).
        CHECK( MobileModLoader::GetMergedHackEntries(
            "CustomDialogueCharacterCodes.ini", entries ) );
        CHECK_EQ( entries.size(), static_cast< std::size_t >( 4 ) );
        if( entries.size() == 4 )
        {
            CHECK_EQ( entries[ 0 ].key, std::string( "boy4" ) );
            CHECK_EQ( entries[ 0 ].value, std::string( "boy1" ) );
            CHECK_EQ( entries[ 1 ].key, std::string( "sanjay" ) );
            CHECK_EQ( entries[ 1 ].value, std::string( "San2" ) );
            CHECK_EQ( entries[ 2 ].key, std::string( "h_nac3" ) );
            CHECK_EQ( entries[ 2 ].value, std::string( "homer" ) );
            CHECK_EQ( entries[ 3 ].key, std::string( "newcode" ) );
            CHECK_EQ( entries[ 3 ].value, std::string( "New" ) );
        }
        CHECK( !MobileModLoader::GetMergedHackEntries(
            "MissingAdditive.ini", entries ) );
        CHECK( entries.empty() );

        // Empty CustomStatsTotals.ini is still present (presence activates the hack).
        std::string emptyText;
        CHECK( MobileModLoader::GetHackFileText( "CustomStatsTotals.ini", emptyText ) );
        CHECK( emptyText.empty() );

        // Missing boolean key is not silently true/false.
        CHECK( !MobileModLoader::GetHackSettingBool( "BugFixes.ini", "Visual",
                                                     "Missing", flag ) );

        std::string scoped;
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 1, 2, "MISSION_KEY", scoped ) );
        CHECK_EQ( scoped, std::string( "level-one-mission-two" ) );
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 1, 1, "MISSION_KEY", scoped ) );
        CHECK_EQ( scoped, std::string( "level-one" ) );
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 2, 1, "LEVEL_KEY", scoped ) );
        CHECK_EQ( scoped, std::string( "global-level" ) );
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 2, 1, "GLOBAL_KEY", scoped ) );
        CHECK_EQ( scoped, std::string( "global" ) );
        CHECK( !MobileModLoader::GetCustomTextOverrideForScope(
            "English", 2, 1, "MISSING_SCOPED", scoped ) );
        CHECK_EQ( scoped, std::string() );

        // Real FCM CustomText sections: mission-scoped strings apply only in
        // their level/mission and never leak into the global (front-end) text.
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 1, 2, "MISSION_OBJECTIVE_40", scoped ) );
        CHECK_EQ( scoped, std::string( "GET AWAY FROM LOU" ) );
        CHECK( MobileModLoader::GetCustomTextOverrideForScope(
            "English", 4, 5, "MISSION_OBJECTIVE_178", scoped ) );
        CHECK_EQ( scoped, std::string( "GET AWAY FROM THE BLACK CAR" ) );
        CHECK( !MobileModLoader::GetCustomTextOverrideForScope(
            "English", 4, 5, "MISSION_OBJECTIVE_40", scoped ) );
        CHECK( !MobileModLoader::GetCustomTextOverrideForScope(
            "English", 1, 2, "MISSION_OBJECTIVE_178", scoped ) );
        CHECK( !MobileModLoader::GetCustomTextOverride(
            "English", "MISSION_OBJECTIVE_40", scoped ) );
        CHECK( !MobileModLoader::GetCustomTextOverride(
            "English", "MISSION_OBJECTIVE_178", scoped ) );

        // CustomCarSupport.ini: repeated [FakeWheel] sections are grouped by
        // sectionIndex and repeated per-car keys keep their file order.
        CHECK( MobileModLoader::GetHackEntries(
            "CustomCarSupport.ini", entries ) );
        bool sawFakeWheel1 = false;
        bool sawHidden0 = false;
        unsigned int fakeWheelSection1 = 0;
        unsigned int fakeWheelSection2 = 0;
        bool sawRockeIndex = false;
        bool sawRockeHusk = false;
        bool sawIsHusk = false;
        int rockeFakeWheelCount = 0;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].section == "FakeWheel" &&
                entries[ i ].key == "Name" &&
                entries[ i ].value == "fakewheel_1" )
            {
                sawFakeWheel1 = true;
                fakeWheelSection1 = entries[ i ].sectionIndex;
            }
            if( entries[ i ].section == "FakeWheel" &&
                entries[ i ].key == "Name" &&
                entries[ i ].value == "HiddenCarsSuspension0" )
            {
                sawHidden0 = true;
                fakeWheelSection2 = entries[ i ].sectionIndex;
            }
            if( entries[ i ].section == "rocke_v" &&
                entries[ i ].key == "Index" &&
                entries[ i ].value == "80" )
            {
                sawRockeIndex = true;
            }
            if( entries[ i ].section == "rocke_v" &&
                entries[ i ].key == "Husk" &&
                entries[ i ].value == "rocke_H" )
            {
                sawRockeHusk = true;
            }
            if( entries[ i ].section == "rocke_v" &&
                entries[ i ].key == "FakeWheel" )
            {
                rockeFakeWheelCount++;
            }
            if( entries[ i ].section == "rocke_H" &&
                entries[ i ].key == "IsHusk" &&
                entries[ i ].value == "1" )
            {
                sawIsHusk = true;
            }
        }
        CHECK( sawFakeWheel1 );
        CHECK( sawHidden0 );
        CHECK( fakeWheelSection1 != fakeWheelSection2 );
        CHECK( sawRockeIndex );
        CHECK( sawRockeHusk );
        CHECK( sawIsHusk );
        CHECK_EQ( rockeFakeWheelCount, 2 );

        // CustomLimits.ini / CustomInteriorSupport.ini / CustomTriggerActions.ini
        // are exposed as raw entries with per-section indices and repeated keys.
        CHECK( MobileModLoader::GetHackEntries( "CustomLimits.ini", entries ) );
        bool sawSkidLimit = false;
        bool sawHuskLimit = false;
        bool sawRoadLimit = false;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].section == "Cars" &&
                entries[ i ].key == "SkidMarkLimit" &&
                entries[ i ].value == "100" )
            {
                sawSkidLimit = true;
            }
            if( entries[ i ].section == "Cars" &&
                entries[ i ].key == "HuskLimit" &&
                entries[ i ].value == "10" )
            {
                sawHuskLimit = true;
            }
            if( entries[ i ].section == "Roads" &&
                entries[ i ].key == "RoadLimit" &&
                entries[ i ].value == "600" )
            {
                sawRoadLimit = true;
            }
        }
        CHECK( sawSkidLimit );
        CHECK( sawHuskLimit );
        CHECK( sawRoadLimit );

        CHECK( MobileModLoader::GetHackEntries( "CustomInteriorSupport.ini",
                                                entries ) );
        bool sawMoe1 = false;
        bool sawBartroom = false;
        bool sawMoeMirror = false;
        bool sawBartMirror = false;
        bool sawResetAmbient = false;
        unsigned int moeSection = 0;
        unsigned int bartSection = 0;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].section == "Interior" &&
                entries[ i ].key == "Name" &&
                entries[ i ].value == "moe1" )
            {
                sawMoe1 = true;
                moeSection = entries[ i ].sectionIndex;
            }
            if( entries[ i ].section == "Interior" &&
                entries[ i ].key == "Name" &&
                entries[ i ].value == "bartroom" )
            {
                sawBartroom = true;
                bartSection = entries[ i ].sectionIndex;
            }
            if( entries[ i ].section == "Interior" &&
                entries[ i ].key == "MirrorWX" )
            {
                if( entries[ i ].value == "1609.5" )
                {
                    sawMoeMirror = true;
                }
                if( entries[ i ].value == "-0.05" )
                {
                    sawBartMirror = true;
                }
            }
            if( entries[ i ].section == "Interior" &&
                entries[ i ].key == "ResetAmbientCharacter" &&
                entries[ i ].value == "moe" )
            {
                sawResetAmbient = true;
            }
        }
        CHECK( sawMoe1 );
        CHECK( sawBartroom );
        CHECK( moeSection != bartSection );
        CHECK( sawMoeMirror );
        CHECK( sawBartMirror );
        CHECK( sawResetAmbient );

        CHECK( MobileModLoader::GetHackEntries( "CustomTriggerActions.ini",
                                                entries ) );
        int locatorNames = 0;
        bool sawTriggerType = false;
        bool sawActionType = false;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].section == "Trigger" &&
                entries[ i ].key == "LocatorName" )
            {
                locatorNames++;
            }
            if( entries[ i ].section == "Trigger" &&
                entries[ i ].key == "LocatorType" &&
                entries[ i ].value == "13" )
            {
                sawTriggerType = true;
            }
            if( entries[ i ].section == "Action" &&
                entries[ i ].key == "Type" &&
                entries[ i ].value == "ChangeTrafficGroup" )
            {
                sawActionType = true;
            }
        }
        CHECK_EQ( locatorNames, 2 );
        CHECK( sawTriggerType );
        CHECK( sawActionType );

        // Built-in LensFlare mod is treated as enabled for Lua scripts.
        {
            MobileModLoader::Lua::MmlLuaModContext builtinContext(
                "high.lmlm" );
            CHECK( builtinContext.IsModEnabled( "LensFlare" ) );
            CHECK( builtinContext.IsModEnabled( "lensflare" ) );
            std::vector< std::string > enabledNames;
            builtinContext.GetEnabledMods( enabledNames );
            bool hasLensFlare = false;
            for( std::size_t i = 0; i < enabledNames.size(); ++i )
            {
                if( enabledNames[ i ] == "LensFlare" )
                {
                    hasLensFlare = true;
                }
            }
            CHECK( hasLensFlare );
        }

        // RequiredHack lookups see enabled mods only.
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            "DynamicTreeNodeEntityLimits" ) );
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            "dynamictreenodeentitylimits" ) );
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            "CustomTriggerActions" ) );
        CHECK( !MobileModLoader::IsHackRequestedByEnabledMod(
            "CustomAudioSupport" ) );
        CHECK( !MobileModLoader::IsHackRequestedByEnabledMod(
            "NotARealHack" ) );

        // Disable both mods and publish an empty snapshot so the global
        // registry does not leak these hack files into later tests.
        CHECK( manager.SetModEnabled( "low.lmlm", false ) );
        CHECK( manager.SetModEnabled( "high.lmlm", false ) );
        CHECK( !MobileModLoader::IsHackRequestedByEnabledMod(
            "DynamicTreeNodeEntityLimits" ) );
        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestBaseGameFiles()
    {
        const std::string root = MakeTempDir();
        CHECK( !root.empty() );
        if( root.empty() )
        {
            return;
        }
        CHECK( MakeDirs( root, "art/frontend/scrooby/resource/txtbible" ) );
        CHECK( MakeDirs( root, "sound/scripts" ) );
        CHECK( MakeDirs( root, "cache" ) );
        CHECK( MakeDirs( root, "mods" ) );
        CHECK( MakeDirs( root, "UserData/SavedGames" ) );

        CHECK( WriteFile( root + "/art/frontend/scrooby/resource/txtbible/srr2.p3d",
                          "LOOSE_P3D" ) );
        CHECK( WriteFile( root + "/art/shared.p3d", "LOOSE_SHARED" ) );
        CHECK( WriteFile( root + "/sound/scripts/title.txt", "LOOSE_TITLE" ) );
        CHECK( WriteFile( root + "/UserData/SavedGames/Save1", "SAVE" ) );

        RcfWriter rcf;
        rcf.Add( "sound\\scripts\\dialog.spt", "RCF_DIALOG" );
        rcf.Add( "conversations\\c_ketchup_1_noboxconv_mrg_l4m3.rsd",
                 "RCF_CONV" );
        rcf.Add( "sound/scripts/slash.spt", "RCF_SLASH" );
        rcf.Add( "art\\shared.p3d", "RCF_SHARED" );
        rcf.Add( "art\\frontend\\scrooby\\resource\\txtbible\\srr2.p3d",
                 "RCF_P3D" );
        CHECK( rcf.Write( root + "/scripts.rcf" ) );
        CHECK( WriteFile( root + "/broken.rcf", "not a cement library" ) );

        std::shared_ptr< MobileModLoader::BaseGameFileSystem > base(
            new MobileModLoader::DirectoryBaseGameFileSystem( root ) );

        bool isDir = true;
        CHECK( base->Exists( "art/frontend/scrooby/resource/txtbible/srr2.p3d",
                             isDir ) );
        CHECK( !isDir );
        CHECK( base->Exists( "art/frontend", isDir ) );
        CHECK( isDir );
        CHECK( base->Exists( "sound/scripts/Dialog.SPT", isDir ) );
        CHECK( !isDir );
        CHECK( !base->Exists( "sound/scripts/missing.spt", isDir ) );

        std::vector< std::pair< std::string, bool > > dirEntries;
        CHECK( base->GetDirectoryEntries( "sound/scripts", dirEntries ) );
        bool sawTitle = false;
        for( std::size_t i = 0; i < dirEntries.size(); ++i )
        {
            if( dirEntries[ i ].first == "title.txt" &&
                !dirEntries[ i ].second )
            {
                sawTitle = true;
            }
        }
        CHECK( sawTitle );
        CHECK( base->GetDirectoryEntries( "art/frontend", dirEntries ) );
        bool sawScrooby = false;
        for( std::size_t i = 0; i < dirEntries.size(); ++i )
        {
            if( dirEntries[ i ].first == "scrooby" &&
                dirEntries[ i ].second )
            {
                sawScrooby = true;
            }
        }
        CHECK( sawScrooby );
        CHECK( !base->GetDirectoryEntries( "art/shared.p3d", dirEntries ) );
        CHECK( !base->GetDirectoryEntries( "UserData", dirEntries ) );

        MobileModLoader::Lua::VfsLuaFileSystem baseOnlyLuaFs(
            std::shared_ptr< const MobileModLoader::VfsSnapshot >(), base );
        std::vector< std::pair< std::string, bool > > luaEntries;
        CHECK( baseOnlyLuaFs.GetDirectoryEntries(
            "/GameData/sound/scripts", luaEntries ) );
        bool sawLuaTitle = false;
        for( std::size_t i = 0; i < luaEntries.size(); ++i )
        {
            if( luaEntries[ i ].first == "title.txt" &&
                !luaEntries[ i ].second )
            {
                sawLuaTitle = true;
            }
        }
        CHECK( sawLuaTitle );
        CHECK( !baseOnlyLuaFs.GetDirectoryEntries(
            "UserData/SavedGames", luaEntries ) );

        std::string contents;
        CHECK( base->ReadFile(
            "ART/FRONTEND/SCROOBY/RESOURCE/TXTBIBLE/SRR2.P3D", contents ) );
        CHECK_EQ( contents, std::string( "LOOSE_P3D" ) );
        CHECK( base->ReadFile( "sound/scripts/title.txt", contents ) );
        CHECK_EQ( contents, std::string( "LOOSE_TITLE" ) );
        // Cement libraries: backslash key, forward-slash key and case
        // insensitivity; loose files win over an RCF with the same path.
        CHECK( base->ReadFile( "sound/scripts/dialog.spt", contents ) );
        CHECK_EQ( contents, std::string( "RCF_DIALOG" ) );
        CHECK( base->ReadFile(
            "conversations\\c_ketchup_1_noboxconv_mrg_l4m3.rsd", contents ) );
        CHECK_EQ( contents, std::string( "RCF_CONV" ) );
        CHECK( base->ReadFile( "sound/scripts/slash.spt", contents ) );
        CHECK_EQ( contents, std::string( "RCF_SLASH" ) );
        CHECK( base->ReadFile( "art/shared.p3d", contents ) );
        CHECK_EQ( contents, std::string( "LOOSE_SHARED" ) );

        // Missing entries, directories and unsafe/blocked paths fail closed.
        CHECK( !base->ReadFile( "sound/scripts/missing.spt", contents ) );
        CHECK( contents.empty() );
        CHECK( !base->ReadFile( "art/frontend", contents ) );
        CHECK( !base->ReadFile( "../outside.txt", contents ) );
        CHECK( !base->ReadFile( "/sound/scripts/title.txt", contents ) );
        CHECK( !base->ReadFile( "sound/scripts/../../outside.txt", contents ) );
        CHECK( !base->ReadFile( "userdata/SavedGames/Save1", contents ) );
        CHECK( !base->ReadFile( "UserData/SavedGames/Save1", contents ) );
        CHECK( !base->ReadFile( "C:/windows/win.ini", contents ) );

        // Content cache: a second read does not hit the disk; a fresh
        // provider observes the updated file.
        CHECK( WriteFile( root + "/sound/scripts/title.txt", "UPDATED_TITLE" ) );
        CHECK( base->ReadFile( "sound/scripts/title.txt", contents ) );
        CHECK_EQ( contents, std::string( "LOOSE_TITLE" ) );
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > fresh(
            new MobileModLoader::DirectoryBaseGameFileSystem( root ) );
        CHECK( fresh->ReadFile( "sound/scripts/title.txt", contents ) );
        CHECK_EQ( contents, std::string( "UPDATED_TITLE" ) );

        // Size limit applies to loose files and RCF entries.
        MobileModLoader::BaseGameFileLimits sizeLimits;
        sizeLimits.maxFileSize = 4;
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > sized(
            new MobileModLoader::DirectoryBaseGameFileSystem( root,
                                                               sizeLimits ) );
        CHECK( WriteFile( root + "/five.bin", "12345" ) );
        CHECK( WriteFile( root + "/four.bin", "1234" ) );
        CHECK( sized->ReadFile( "four.bin", contents ) );
        CHECK_EQ( contents, std::string( "1234" ) );
        CHECK( !sized->ReadFile( "five.bin", contents ) );
        CHECK( contents.empty() );
        CHECK( !sized->ReadFile( "sound/scripts/dialog.spt", contents ) );

        // Time limit (0 expires immediately).
        MobileModLoader::BaseGameFileLimits timeLimits;
        timeLimits.timeoutMs = 0;
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > immediate(
            new MobileModLoader::DirectoryBaseGameFileSystem( root,
                                                               timeLimits ) );
        CHECK( !immediate->ReadFile( "four.bin", contents ) );

        // Bounded LRU cache.
        CHECK( WriteFile( root + "/cache/a.bin", "AAAA" ) );
        CHECK( WriteFile( root + "/cache/b.bin", "BBBB" ) );
        CHECK( WriteFile( root + "/cache/c.bin", "CCCC" ) );
        MobileModLoader::BaseGameFileLimits cacheLimits;
        cacheLimits.maxCacheEntryBytes = 4;
        cacheLimits.maxCacheBytes = 8;
        cacheLimits.maxCacheEntries = 2;
        MobileModLoader::DirectoryBaseGameFileSystem lru( root, cacheLimits );
        CHECK( lru.ReadFile( "cache/a.bin", contents ) );
        CHECK_EQ( contents, std::string( "AAAA" ) );
        CHECK( lru.ReadFile( "cache/b.bin", contents ) );
        CHECK_EQ( contents, std::string( "BBBB" ) );
        CHECK( WriteFile( root + "/cache/a.bin", "ZZZZ" ) );
        CHECK( lru.ReadFile( "cache/a.bin", contents ) );
        CHECK_EQ( contents, std::string( "AAAA" ) ); // cached, LRU refreshed
        CHECK( lru.ReadFile( "cache/c.bin", contents ) ); // evicts b
        CHECK( WriteFile( root + "/cache/a.bin", "WWWW" ) );
        CHECK( lru.ReadFile( "cache/a.bin", contents ) );
        CHECK_EQ( contents, std::string( "AAAA" ) ); // still cached, refreshed
        CHECK( WriteFile( root + "/cache/b.bin", "YYYY" ) );
        CHECK( lru.ReadFile( "cache/b.bin", contents ) );
        CHECK_EQ( contents, std::string( "YYYY" ) );
        CHECK( lru.ReadFile( "cache/a.bin", contents ) );
        CHECK_EQ( contents, std::string( "AAAA" ) );

        // Concurrent reads on the shared provider are serialized by its
        // internal lock and stay correct.
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > shared(
            new MobileModLoader::DirectoryBaseGameFileSystem( root ) );
        std::atomic< int > mismatches( 0 );
        const auto worker = [ &shared, &mismatches ]() {
            for( int i = 0; i < 50; ++i )
            {
                std::string value;
                if( !shared->ReadFile( "sound/scripts/dialog.spt", value ) ||
                    value != "RCF_DIALOG" )
                {
                    ++mismatches;
                }
                if( !shared->ReadFile(
                        "art/frontend/scrooby/resource/txtbible/srr2.p3d",
                        value ) || value != "LOOSE_P3D" )
                {
                    ++mismatches;
                }
            }
        };
        std::thread firstReader( worker );
        std::thread secondReader( worker );
        firstReader.join();
        secondReader.join();
        CHECK_EQ( mismatches.load(), 0 );

        // VFS + base provider: mods still win, /Mods does not fall back to
        // base files, and /UserData stays blocked.
        LspaWriter writer;
        std::vector< ArchiveFile > files = {
            ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=A\n" },
            ArchiveFile{ "CustomFiles/art/shared.p3d", "MOD_SHARED" },
            ArchiveFile{ "Resources/ReadBase.lua",
                "local Path = GetPath()\n"
                "local Data = ReadFile(\"/GameData/\" .. Path)\n"
                "assert(Data == \"RCF_DIALOG\", \"base read: \" .. tostring(Data))\n"
                "assert(Exists(\"/GameData/\" .. Path, true, false))\n"
                "Redirect(\"/Mods/a.lmlm/Resources/result.bin\")\n" },
            ArchiveFile{ "Resources/result.bin", "RESULT" } };
        CHECK( writer.Write( root + "/mods/a.lmlm", files ) );

        MobileModLoader::ModContent modContent;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( root + "/mods/a.lmlm" ), modContent, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( modContent, 0 );
        std::vector< MobileModLoader::ModContent > contentsList( 1, modContent );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contentsList, error ) );

        std::shared_ptr< MobileModLoader::BaseGameFileSystem > baseForLua(
            new MobileModLoader::DirectoryBaseGameFileSystem( root ) );
        MobileModLoader::Lua::VfsLuaFileSystem fs( snapshot, baseForLua );
        CHECK( fs.ReadFile( "/GameData/sound/scripts/dialog.spt", contents ) );
        CHECK_EQ( contents, std::string( "RCF_DIALOG" ) );
        CHECK( fs.Exists( "/GameData/sound/scripts/dialog.spt", true, false ) );
        CHECK( !fs.Exists( "/GameData/sound/scripts/dialog.spt", false, true ) );
        CHECK( fs.ReadFile( "/GameData/art/shared.p3d", contents ) );
        CHECK_EQ( contents, std::string( "MOD_SHARED" ) );
        CHECK( fs.ReadFile( "sound/scripts/slash.spt", contents ) );
        CHECK_EQ( contents, std::string( "RCF_SLASH" ) );
        CHECK( !fs.Exists( "/UserData/SavedGames/Save1", false, false ) );
        CHECK( !fs.ReadFile( "/UserData/SavedGames/Save1", contents ) );
        CHECK( !fs.Exists( "/Mods/a.lmlm/art/shared.p3d", true, false ) );
        CHECK( !fs.ReadFile( "/Mods/a.lmlm/art/shared.p3d", contents ) );

        // Lua API binding sees the base files through ReadFile/Exists.
        MobileModLoader::Lua::LuaState state;
        MobileModLoader::Lua::MmlLuaModContext context( "a.lmlm" );
        MobileModLoader::Lua::DefaultLuaDiagnostics diagnostics;
        CHECK( MobileModLoader::Lua::RegisterLauncherAPI( state, fs, context,
                                                          diagnostics ) );
        std::string luaError;
        const bool luaOk = state.Execute(
            "assert(ReadFile('/GameData/sound/scripts/dialog.spt') == 'RCF_DIALOG')\n"
            "assert(ReadFile('/GameData/art/shared.p3d') == 'MOD_SHARED')\n"
            "assert(Exists('/GameData/sound/scripts/dialog.spt', true, false))\n"
            "assert(ReadFile('/UserData/SavedGames/Save1') == nil)\n"
            "assert(ReadFile('/Mods/a.lmlm/art/shared.p3d') == nil)\n",
            luaError );
        if( !luaOk )
        {
            std::printf( "Lua base file assertion failed: %s\n",
                         luaError.c_str() );
        }
        CHECK( luaOk );

        // Path handler host: the same script fails without a base provider
        // and reads the RCF file through the injected provider.
        std::string redirected;
        std::string handlerError;
        MobileModLoader::Lua::PathHandlerHost noBaseHost( &diagnostics );
        CHECK( !noBaseHost.Run( snapshot, "a.lmlm", "Resources/ReadBase.lua",
                                "sound\\scripts\\dialog.spt", redirected,
                                handlerError ) );
        CHECK( redirected.empty() );
        CHECK( !handlerError.empty() );
        MobileModLoader::Lua::PathHandlerHost baseHost( &diagnostics,
                                                        1000000ULL,
                                                        baseForLua );
        redirected.clear();
        handlerError.clear();
        const bool baseHandlerOk = baseHost.Run(
            snapshot, "a.lmlm", "Resources/ReadBase.lua",
            "sound\\scripts\\dialog.spt", redirected, handlerError );
        if( !baseHandlerOk )
        {
            std::printf( "base handler failed: %s\n", handlerError.c_str() );
        }
        CHECK( baseHandlerOk );
        CHECK_EQ( redirected,
                  std::string( "/Mods/a.lmlm/Resources/result.bin" ) );

        // Optional dialogue RCF probe used by the sound manager: PAL assets
        // may ship only dialogs.rcf, English-only assets only dialog.rcf, and
        // some installations may have neither. The probe must not report
        // absent files or directories as present.
        const char* oldGameRoot = std::getenv( "SHAR_GAME_ROOT" );
        const std::string oldGameRootValue =
            oldGameRoot != NULL ? oldGameRoot : "";
        const bool hadGameRoot = oldGameRoot != NULL;
        setenv( "SHAR_GAME_ROOT", root.c_str(), 1 );

        CHECK( !MobileModLoader::GameFileExists( "dialogs.rcf" ) );
        CHECK( !MobileModLoader::GameFileExists( "dialog.rcf" ) );
        CHECK( WriteFile( root + "/dialogs.rcf", "SPANISH_DIALOG" ) );
        CHECK( MobileModLoader::GameFileExists( "dialogs.rcf" ) );
        CHECK( MobileModLoader::GameFileExists( "DIALOGS.RCF" ) );
        CHECK( MobileModLoader::GameFileExists( "/dialogs.rcf" ) );
        CHECK( MobileModLoader::GameFileExists( "GameData/dialogs.rcf" ) );
        CHECK( !MobileModLoader::GameFileExists( "dialog.rcf" ) );
        CHECK( !MobileModLoader::GameFileExists( "dialogf.rcf" ) );
        CHECK( MakeDirs( root, "not-a-file.rcf" ) );
        CHECK( !MobileModLoader::GameFileExists( "not-a-file.rcf" ) );

        // Multilingual PAL: both files exist and are reported independently.
        CHECK( WriteFile( root + "/dialog.rcf", "ENGLISH_DIALOG" ) );
        CHECK( MobileModLoader::GameFileExists( "dialogs.rcf" ) );
        CHECK( MobileModLoader::GameFileExists( "dialog.rcf" ) );

        // No dialogue RCF at all in a clean root.
        const std::string emptyRoot = MakeTempDir();
        CHECK( !emptyRoot.empty() );
        if( !emptyRoot.empty() )
        {
            setenv( "SHAR_GAME_ROOT", emptyRoot.c_str(), 1 );
            CHECK( !MobileModLoader::GameFileExists( "dialog.rcf" ) );
            CHECK( !MobileModLoader::GameFileExists( "dialogs.rcf" ) );
        }

        if( hadGameRoot )
        {
            setenv( "SHAR_GAME_ROOT", oldGameRootValue.c_str(), 1 );
        }
        else
        {
            unsetenv( "SHAR_GAME_ROOT" );
        }
        if( !emptyRoot.empty() )
        {
            RemoveTree( emptyRoot );
        }
        RemoveTree( root );
    }

    void TestModDependencies()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        // a conflicts with b (unilateral declaration).
        files = {
            ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=A\nConflictingMod=b\n" },
            ArchiveFile{ "CustomFiles/a.txt", "A" } };
        CHECK( writer.Write( dir + "/a.lmlm", files ) );

        files = {
            ArchiveFile{ "Meta.ini",
                         "[Miscellaneous]\nTitle=B\nInternalName=ModB\n" },
            ArchiveFile{ "CustomFiles/b.txt", "B" } };
        CHECK( writer.Write( dir + "/b.lmlm", files ) );

        // c requires b.
        files = {
            ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=C\nRequiredMod=b\n" },
            ArchiveFile{ "CustomFiles/c.txt", "C" } };
        CHECK( writer.Write( dir + "/c.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );

        const MobileModLoader::ModInfo* a = FindModInfo( manager, "a.lmlm" );
        const MobileModLoader::ModInfo* b = FindModInfo( manager, "b.lmlm" );
        CHECK( a != NULL );
        CHECK( b != NULL );
        if( a == NULL || b == NULL )
        {
            RemoveTree( dir );
            return;
        }

        // The conflict is detected even though only a declares it.
        CHECK( a->capabilities.compatibility ==
               MobileModLoader::ModCompatibility::Partial );
        CHECK( a->capabilities.compatibilityReason.find( "conflictos" ) !=
               std::string::npos );
        CHECK( b->capabilities.compatibility ==
               MobileModLoader::ModCompatibility::Partial );

        // Disabling b clears the active conflict immediately.
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );
        a = FindModInfo( manager, "a.lmlm" );
        CHECK( a != NULL );
        CHECK( a->capabilities.compatibility ==
               MobileModLoader::ModCompatibility::Compatible );

        // Reciprocal declaration: now b declares a.
        files = {
            ArchiveFile{ "Meta.ini",
                         "[Miscellaneous]\nTitle=B\nInternalName=ModB\n"
                         "ConflictingMod=a\n" },
            ArchiveFile{ "CustomFiles/b.txt", "B" } };
        CHECK( writer.Write( dir + "/b.lmlm", files ) );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        a = FindModInfo( manager, "a.lmlm" );
        CHECK( a != NULL );
        CHECK( a->capabilities.compatibility ==
               MobileModLoader::ModCompatibility::Partial );

        // RequiredMod: installed but disabled.
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );
        CHECK( manager.SetModEnabled( "c.lmlm", true ) );
        const MobileModLoader::ModInfo* c = FindModInfo( manager, "c.lmlm" );
        CHECK( c != NULL );
        if( c != NULL )
        {
            CHECK( c->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( c->capabilities.compatibilityReason.find( "deshabilitada" ) !=
                   std::string::npos );
        }

        // RequiredMod: enabled and compatible.
        files = {
            ArchiveFile{ "Meta.ini",
                         "[Miscellaneous]\nTitle=B\nInternalName=ModB\n" },
            ArchiveFile{ "CustomFiles/b.txt", "B" } };
        CHECK( writer.Write( dir + "/b.lmlm", files ) );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", false ) );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        c = FindModInfo( manager, "c.lmlm" );
        CHECK( c != NULL );
        if( c != NULL )
        {
            CHECK( c->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Compatible );
        }

        // RequiredMod: enabled but incompatible (b needs unsupported text).
        files = {
            ArchiveFile{ "Meta.ini",
                         "[Miscellaneous]\nTitle=B\nInternalName=ModB\n"
                         "RequiredHack=CustomText\n" },
            ArchiveFile{ "CustomFiles/b.txt", "B" } };
        CHECK( writer.Write( dir + "/b.lmlm", files ) );
        CHECK( manager.Refresh() );
        c = FindModInfo( manager, "c.lmlm" );
        CHECK( c != NULL );
        if( c != NULL )
        {
            CHECK( c->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( c->capabilities.compatibilityReason.find( "incompatible" ) !=
                   std::string::npos );
        }

        // RequiredMod: missing after removal.
        CHECK( std::remove( ( dir + "/b.lmlm" ).c_str() ) == 0 );
        CHECK( manager.Refresh() );
        c = FindModInfo( manager, "c.lmlm" );
        CHECK( c != NULL );
        if( c != NULL )
        {
            CHECK( c->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( c->capabilities.compatibilityReason.find( "falta" ) !=
                   std::string::npos );
        }

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestRewardGateAndScripts()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Scripts\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     "BindReward( \"x\", \"art\\chars\\x_m.p3d\", "
                                     "\"skin\", \"forsale\", 1, 10, \"interior\" );" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/missions/rewards.mfk",
                                     "BindReward( ... );" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/level01/level.mfk",
                                     "BindReward( \"y\", \"art\\chars\\y_m.p3d\", "
                                     "\"skin\", \"forsale\", 1, 10, \"interior\" );" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/level01/other.mfk",
                                     "SetPedGroup( 1 );" } );
        CHECK( writer.Write( dir + "/scripts.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/scripts.lmlm" ), content, error ) );
        CHECK_EQ( content.blockedFiles, 0u );

        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        MobileModLoader::VfsFile resolved;
        CHECK( vfs.Resolve( "scripts/missions/rewards.mfk", resolved ) );

        // Non-reward scripts are still mounted: the gate is path-specific.
        CHECK( vfs.Resolve( "scripts/missions/level01/other.mfk", resolved ) );

        // Documented gap: a level script can call the globally registered
        // BindReward command (missionscriptloader.cpp:326). The MML gate does
        // not block it; the engine-side capacity guards are the protection.
        CHECK( vfs.Resolve( "scripts/missions/level01/level.mfk", resolved ) );

        RemoveTree( dir );
    }

    std::string RewardLine( const std::string& name, const std::string& file,
                            const std::string& type, const std::string& quest,
                            int level, int cost = 0,
                            const std::string& seller = "interior" )
    {
        char buffer[ 320 ];
        if( quest == "forsale" )
        {
            std::snprintf( buffer, sizeof( buffer ),
                           "BindReward( \"%s\", \"%s\", \"%s\", \"%s\", %d, %d, \"%s\" );",
                           name.c_str(), file.c_str(), type.c_str(), quest.c_str(),
                           level, cost, seller.c_str() );
        }
        else
        {
            std::snprintf( buffer, sizeof( buffer ),
                           "BindReward( \"%s\", \"%s\", \"%s\", \"%s\", %d );",
                           name.c_str(), file.c_str(), type.c_str(), quest.c_str(), level );
        }
        return buffer;
    }

    MobileModLoader::RewardCommand ParseRewardCommand( const std::string& line )
    {
        MobileModLoader::RewardScript script;
        script.Parse( line );
        const std::vector< MobileModLoader::RewardCommand >& commands = script.GetCommands();
        return commands.empty() ? MobileModLoader::RewardCommand() : commands[ 0 ];
    }

    std::string DefaultsOnlyRewardScript()
    {
        std::string text;
        for( int level = 1; level <= 7; ++level )
        {
            text += RewardLine( "def_skin", "art\\chars\\homer_m.p3d", "skin",
                                "defaultskin", level ) + "\n";
            text += RewardLine( "def_car", "art\\cars\\famil_v.p3d", "car",
                                "defaultcar", level ) + "\n";
        }
        return text;
    }

    std::string SelfContainedRewardScript( int index )
    {
        std::string text = DefaultsOnlyRewardScript();
        char name[ 32 ];
        std::snprintf( name, sizeof( name ), "mod%02d_a", index );
        text += RewardLine( name, std::string( "art\\chars\\" ) + name + "_m.p3d",
                            "skin", "forsale", ( index % 7 ) + 1, 100, "interior" ) + "\n";
        return text;
    }

    void TestRewardScript()
    {
        MobileModLoader::RewardScript script;
        script.Parse(
            "// comment\n"
            "BindReward( \"h_work\", \"art\\chars\\h_work_m.p3d\", \"skin\", \"forsale\", 1, 50, \"interior\" ); // tail\n"
            "BindReward( \"x\", \"y\", \"car\", \"defaultcar\", 2 );\n"
            "SetCarAttributes( \"famil_v\", 1.0, 2.0, 3.0, 4.0 );\n"
            "SomethingElse( 1, 2 );\n"
            "BindReward( \"broken\" );\n" );

        const std::vector< MobileModLoader::RewardCommand >& commands =
            script.GetCommands();
        CHECK_EQ( static_cast< unsigned int >( commands.size() ), 5u );
        CHECK( commands[ 0 ].kind == MobileModLoader::RewardCommand::Kind::BindReward );
        CHECK_EQ( commands[ 0 ].name, std::string( "h_work" ) );
        CHECK_EQ( commands[ 0 ].fileName, std::string( "art\\chars\\h_work_m.p3d" ) );
        CHECK_EQ( commands[ 0 ].level, 1 );
        CHECK_EQ( commands[ 0 ].cost, 50 );
        CHECK_EQ( commands[ 0 ].seller, std::string( "interior" ) );
        CHECK_EQ( commands[ 0 ].lineNumber, static_cast< std::size_t >( 2 ) );
        CHECK( commands[ 1 ].kind == MobileModLoader::RewardCommand::Kind::BindReward );
        CHECK_EQ( commands[ 1 ].cost, 0 );
        CHECK( commands[ 2 ].kind == MobileModLoader::RewardCommand::Kind::SetCarAttributes );
        CHECK_EQ( commands[ 2 ].carName, std::string( "famil_v" ) );
        CHECK( commands[ 3 ].kind == MobileModLoader::RewardCommand::Kind::Other );
        CHECK( commands[ 4 ].kind == MobileModLoader::RewardCommand::Kind::Other );
        CHECK_EQ( static_cast< unsigned int >( script.GetWarnings().size() ), 1u );

        // Reusing the instance resets commands and warnings.
        script.Parse( "BindReward( \"only\", \"only.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" );" );
        CHECK_EQ( static_cast< unsigned int >( script.GetCommands().size() ), 1u );
        CHECK( script.GetWarnings().empty() );
        CHECK_EQ( script.GetCommands()[ 0 ].name, std::string( "only" ) );

        // Escaped quotes do not end the string for comment stripping.
        MobileModLoader::RewardScript quoted;
        quoted.Parse(
            "BindReward( \"a\\\"b//c\", \"x.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" );\n"
            "BindReward( \"plain\", \"x.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" ); // tail\n" );
        CHECK_EQ( static_cast< unsigned int >( quoted.GetCommands().size() ), 2u );
        CHECK( quoted.GetCommands()[ 0 ].name.find( "//c" ) != std::string::npos );
        CHECK( quoted.GetCommands()[ 1 ].raw.find( "tail" ) == std::string::npos );

        // A real comment outside the string is removed; // inside is kept.
        MobileModLoader::RewardScript urls;
        urls.Parse( "BindReward( \"u\", \"http://host/x.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" ); // gone\n" );
        CHECK_EQ( static_cast< unsigned int >( urls.GetCommands().size() ), 1u );
        CHECK_EQ( urls.GetCommands()[ 0 ].fileName, std::string( "http://host/x.p3d" ) );
        CHECK( urls.GetCommands()[ 0 ].raw.find( "gone" ) == std::string::npos );

        // Escaped backslash inside a string does not end the string either.
        MobileModLoader::RewardScript backslashes;
        backslashes.Parse(
            "BindReward( \"a\\\\b\", \"x.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" ); // gone\n" );
        CHECK_EQ( static_cast< unsigned int >( backslashes.GetCommands().size() ), 1u );
        CHECK_EQ( backslashes.GetCommands()[ 0 ].name, std::string( "a\\\\b" ) );
        CHECK( backslashes.GetCommands()[ 0 ].raw.find( "gone" ) == std::string::npos );

        // Malformed string: no crash, the command is kept.
        MobileModLoader::RewardScript malformed;
        malformed.Parse( "BindReward( \"a, \"b\", \"skin\", \"forsale\", 1, 1, \"interior\" );" );
        CHECK_EQ( static_cast< unsigned int >( malformed.GetCommands().size() ), 1u );

        // Unexpected end of file: an unterminated command stays opaque.
        MobileModLoader::RewardScript eof;
        eof.Parse( "BindReward( \"a\", \"x.p3d\", \"skin\"" );
        CHECK_EQ( static_cast< unsigned int >( eof.GetCommands().size() ), 1u );
        CHECK( eof.GetCommands()[ 0 ].kind == MobileModLoader::RewardCommand::Kind::Other );

        // A file that ends in a comment without a newline.
        MobileModLoader::RewardScript trailingComment;
        trailingComment.Parse( "// only a comment, no newline" );
        CHECK( trailingComment.GetCommands().empty() );
    }

    void TestRewardValidator()
    {
        using namespace MobileModLoader;

        std::vector< RewardIssue > issues;
        RewardCommand valid = ParseRewardCommand(
            RewardLine( "h_work", "art\\chars\\h_work_m.p3d", "skin", "forsale", 1, 50,
                        "interior" ) );
        CHECK( RewardValidator::ValidateEntry( valid, "a.lmlm", issues ) );
        CHECK( issues.empty() );

        issues.clear();
        RewardCommand longName = valid;
        longName.name = std::string( 16, 'a' );
        CHECK( !RewardValidator::ValidateEntry( longName, "a.lmlm", issues ) );

        issues.clear();
        RewardCommand badLevel = valid;
        badLevel.level = 8;
        CHECK( !RewardValidator::ValidateEntry( badLevel, "a.lmlm", issues ) );

        issues.clear();
        RewardCommand badSeller = valid;
        badSeller.seller = "kiosk";
        CHECK( !RewardValidator::ValidateEntry( badSeller, "a.lmlm", issues ) );

        issues.clear();
        RewardCommand badFile = valid;
        badFile.fileName = "..\\evil.p3d";
        CHECK( !RewardValidator::ValidateEntry( badFile, "a.lmlm", issues ) );

        issues.clear();
        badFile.fileName = "\\absolute.p3d";
        CHECK( !RewardValidator::ValidateEntry( badFile, "a.lmlm", issues ) );

        const RewardCommand longModel = ParseRewardCommand(
            RewardLine( "h_working", "art\\chars\\h_working_m.p3d", "skin", "forsale",
                        1, 10, "interior" ) );
        CHECK_EQ( RewardValidator::ModelKey( valid ), std::string( "h_work" ) );
        CHECK_EQ( RewardValidator::ModelKey( longModel ), std::string( "h_work" ) );
        CHECK( RewardValidator::Identity( valid ) !=
               RewardValidator::Identity( longModel ) );

        // Reward names must be ASCII-safe: letters, digits, '_' and '-'.
        const char* rejectedNames[] = { "ñandú", "h working", "h.work", "h/../x", "h$work" };
        for( int i = 0; i < 5; ++i )
        {
            RewardCommand command = valid;
            command.name = rejectedNames[ i ];
            issues.clear();
            CHECK( !RewardValidator::ValidateEntry( command, "a.lmlm", issues ) );
        }
        const char* acceptedNames[] = { "h_work", "h-work_09", "A1" };
        for( int i = 0; i < 3; ++i )
        {
            RewardCommand command = valid;
            command.name = acceptedNames[ i ];
            issues.clear();
            CHECK( RewardValidator::ValidateEntry( command, "a.lmlm", issues ) );
        }

        // File name boundary: mFile[64] allows 63 bytes.
        RewardCommand file63 = valid;
        file63.fileName = std::string( 63, 'f' );
        issues.clear();
        CHECK( RewardValidator::ValidateEntry( file63, "a.lmlm", issues ) );
        RewardCommand file64 = valid;
        file64.fileName = std::string( 64, 'f' );
        issues.clear();
        CHECK( !RewardValidator::ValidateEntry( file64, "a.lmlm", issues ) );

        // ModelKey is the first six bytes: different names can collide.
        CHECK_EQ(
            RewardValidator::ModelKey( ParseRewardCommand(
                RewardLine( "h_work", "a.p3d", "skin", "forsale", 1, 1, "interior" ) ) ),
            RewardValidator::ModelKey( ParseRewardCommand(
                RewardLine( "h_works", "b.p3d", "skin", "forsale", 1, 1, "interior" ) ) ) );
    }

    void TestRewardCatalog()
    {
        using namespace MobileModLoader;

        RewardScript a;
        RewardScript b;
        RewardScript c;
        a.Parse( RewardLine( "h_work", "art\\chars\\h_work_m.p3d", "skin", "forsale",
                             1, 50, "interior" ) + "\n" +
                 RewardLine( "dup", "art\\chars\\dup_m.p3d", "skin", "forsale",
                             1, 10, "interior" ) );
        b.Parse( RewardLine( "dup", "art\\chars\\dup_m.p3d", "skin", "forsale",
                             1, 10, "interior" ) + "\n" +
                 RewardLine( "conf", "art\\chars\\conf_m.p3d", "skin", "forsale",
                             2, 10, "interior" ) );
        c.Parse( RewardLine( "conf", "art\\chars\\conf2_m.p3d", "skin", "forsale",
                             2, 99, "interior" ) );

        const std::string path = "CustomFiles/scripts/missions/rewards.mfk";
        RewardCatalog catalog;
        catalog.AddScript( "a.lmlm", 0, path, a );
        catalog.AddScript( "b.lmlm", 1, path, b );
        catalog.AddScript( "c.lmlm", 2, path, c );

        const RewardCatalogResult result = catalog.Build();
        CHECK_EQ( result.stats.detected, 5u );
        CHECK_EQ( result.stats.valid, 5u );
        CHECK_EQ( result.stats.duplicates, 1u );
        CHECK_EQ( result.stats.incompatible, 1u );
        CHECK_EQ( result.stats.rejected, 0u );
        CHECK_EQ( result.stats.publishable, 3u );

        bool foundConf = false;
        for( std::size_t i = 0; i < result.winners.size(); ++i )
        {
            if( result.winners[ i ].command.name == "conf" )
            {
                foundConf = true;
                CHECK_EQ( result.winners[ i ].sourceMod, std::string( "c.lmlm" ) );
            }
        }
        CHECK( foundConf );

        // Determinism: reverse insertion order gives the same winners.
        RewardCatalog reverse;
        reverse.AddScript( "c.lmlm", 2, path, c );
        reverse.AddScript( "b.lmlm", 1, path, b );
        reverse.AddScript( "a.lmlm", 0, path, a );
        const RewardCatalogResult reverseResult = reverse.Build();
        CHECK_EQ( reverseResult.stats.duplicates, result.stats.duplicates );
        CHECK_EQ( reverseResult.stats.incompatible, result.stats.incompatible );
        CHECK_EQ( reverseResult.stats.publishable, result.stats.publishable );
        for( std::size_t i = 0; i < result.winners.size(); ++i )
        {
            CHECK_EQ( reverseResult.winners[ i ].command.name,
                      result.winners[ i ].command.name );
            CHECK_EQ( reverseResult.winners[ i ].sourceMod,
                      result.winners[ i ].sourceMod );
        }

        // Six-character model prefix collision with different files.
        RewardScript clash;
        clash.Parse( RewardLine( "h_work", "art\\chars\\h_work_m.p3d", "skin",
                                 "forsale", 3, 1, "interior" ) + "\n" +
                     RewardLine( "h_works", "art\\chars\\h_works_m.p3d", "skin",
                                 "forsale", 3, 1, "interior" ) );
        RewardCatalog clashCatalog;
        clashCatalog.AddScript( "clash.lmlm", 0, path, clash );
        const RewardCatalogResult clashResult = clashCatalog.Build();
        CHECK_EQ( clashResult.stats.incompatible, 1u );
        CHECK_EQ( clashResult.stats.publishable, 1u );
        bool foundCollision = false;
        for( std::size_t i = 0; i < clashResult.issues.size(); ++i )
        {
            if( clashResult.issues[ i ].code == "model-prefix-collision" )
            {
                foundCollision = true;
            }
        }
        CHECK( foundCollision );
    }

    void TestRewardComposer()
    {
        using namespace MobileModLoader;

        RewardComposer single;
        single.AddModScript( "one.lmlm", 0,
                             "CustomFiles/scripts/missions/rewards.mfk",
                             SelfContainedRewardScript( 0 ) );
        const RewardComposition one = single.Compose();
        // No explicit original base: never publishable, even when the script
        // looks self-contained. The catalog is still computed.
        CHECK( !one.complete );
        CHECK( !one.publishable );
        CHECK_EQ( one.catalog.stats.publishable, 15u ); // 14 defaults + 1 skin

        // 1, 5, 10 and 20 mods: none is publishable without a base.
        const int counts[] = { 1, 5, 10, 20 };
        for (int countIndex = 0; countIndex < 4; countIndex++ )
        {
            const int count = counts[ countIndex ];
            RewardComposer composer;
            for( int i = 0; i < count; ++i )
            {
                composer.AddModScript( std::string( "mod" ) + std::to_string( i ) + ".lmlm",
                                       i, "CustomFiles/scripts/missions/rewards.mfk",
                                       SelfContainedRewardScript( i ) );
            }
            const RewardComposition composition = composer.Compose();
            CHECK( !composition.complete );
            CHECK( !composition.publishable );
            CHECK_EQ( composition.catalog.stats.detected,
                      static_cast< unsigned int >( count * 15 ) );
            CHECK_EQ( composition.catalog.stats.duplicates,
                      static_cast< unsigned int >( 14 * ( count - 1 ) ) );
            CHECK_EQ( composition.catalog.stats.publishable,
                      static_cast< unsigned int >( 14 + count ) );
            CHECK( composition.capacity.withinBudget );

            // The same mods with an explicit base are complete and publishable.
            RewardComposer withBase;
            withBase.SetBaseScript( SelfContainedRewardScript( 99 ), "original", RewardBaseOrigin::OriginalGame );
            for( int i = 0; i < count; ++i )
            {
                withBase.AddModScript( std::string( "mod" ) + std::to_string( i ) + ".lmlm",
                                       i, "CustomFiles/scripts/missions/rewards.mfk",
                                       SelfContainedRewardScript( i ) );
            }
            const RewardComposition based = withBase.Compose();
            CHECK( based.complete );
            CHECK( based.publishable );

            // Determinism: the same mods added in reverse order produce the
            // same script.
            RewardComposer reversed;
            for( int i = count - 1; i >= 0; --i )
            {
                reversed.AddModScript( std::string( "mod" ) + std::to_string( i ) + ".lmlm",
                                       i, "CustomFiles/scripts/missions/rewards.mfk",
                                       SelfContainedRewardScript( i ) );
            }
            const RewardComposition reversedComposition = reversed.Compose();
            CHECK_EQ( reversedComposition.scriptText, composition.scriptText );
            CHECK_EQ( reversedComposition.catalog.stats.publishable,
                      composition.catalog.stats.publishable );
        }

        // Defaults only: the heuristic still sees a "self-contained" script,
        // but it must not authorize publication.
        RewardComposer defaultsOnly;
        defaultsOnly.AddModScript( "defaults.lmlm", 0, "path", DefaultsOnlyRewardScript() );
        const RewardComposition defaults = defaultsOnly.Compose();
        CHECK( !defaults.complete );
        CHECK( !defaults.publishable );
        CHECK_EQ( defaults.catalog.stats.publishable, 14u );

        // No base and no self-contained script: incomplete and not publishable.
        RewardComposer noBase;
        noBase.AddModScript( "light.lmlm", 0, "CustomFiles/scripts/missions/rewards.mfk",
                             RewardLine( "light", "art\\chars\\light_m.p3d", "skin",
                                         "forsale", 1, 10, "interior" ) );
        const RewardComposition incomplete = noBase.Compose();
        CHECK( !incomplete.complete );
        CHECK( !incomplete.publishable );

        // Supplying the original base makes it complete.
        RewardComposer withBase;
        withBase.SetBaseScript( SelfContainedRewardScript( 99 ), "original", RewardBaseOrigin::OriginalGame );
        withBase.AddModScript( "light.lmlm", 0, "CustomFiles/scripts/missions/rewards.mfk",
                               RewardLine( "light", "art\\chars\\light_m.p3d", "skin",
                                           "forsale", 1, 10, "interior" ) );
        const RewardComposition complete = withBase.Compose();
        CHECK( complete.complete );
        CHECK( complete.publishable );
        CHECK( complete.baseOrigin == RewardBaseOrigin::OriginalGame );
        CHECK_EQ( std::string( BaseOriginName( complete.baseOrigin ) ),
                  std::string( "OriginalGame" ) );

        // A base provided by another mod is not the original: never publishable.
        RewardComposer modBase;
        modBase.SetBaseScript( SelfContainedRewardScript( 99 ), "other-mod.lmlm",
                               RewardBaseOrigin::ModProvided );
        modBase.AddModScript( "light.lmlm", 0, "CustomFiles/scripts/missions/rewards.mfk",
                              RewardLine( "light", "art\\chars\\light_m.p3d", "skin",
                                          "forsale", 1, 10, "interior" ) );
        const RewardComposition modBaseComposition = modBase.Compose();
        CHECK( !modBaseComposition.complete );
        CHECK( !modBaseComposition.publishable );
        CHECK( modBaseComposition.baseOrigin == RewardBaseOrigin::ModProvided );
        CHECK_EQ( std::string( BaseOriginName( modBaseComposition.baseOrigin ) ),
                  std::string( "ModProvided" ) );

        // Unknown origin is not verified either.
        RewardComposer unknownBase;
        unknownBase.SetBaseScript( SelfContainedRewardScript( 99 ), "unknown" );
        unknownBase.AddModScript( "light.lmlm", 0, "CustomFiles/scripts/missions/rewards.mfk",
                                  RewardLine( "light", "art\\chars\\light_m.p3d", "skin",
                                              "forsale", 1, 10, "interior" ) );
        const RewardComposition unknownComposition = unknownBase.Compose();
        CHECK( !unknownComposition.complete );
        CHECK( !unknownComposition.publishable );
        CHECK( unknownComposition.baseOrigin == RewardBaseOrigin::Unknown );

        // No base at all also reports Unknown.
        CHECK( incomplete.baseOrigin == RewardBaseOrigin::Unknown );

        // A tight per-level budget makes the result not publishable.
        RewardCapacityLimits tight;
        tight.maxRewardsPerLevel = 3;
        RewardComposer heavy;
        heavy.SetBaseScript( SelfContainedRewardScript( 99 ), "original", RewardBaseOrigin::OriginalGame );
        for( int i = 0; i < 20; ++i )
        {
            heavy.AddModScript( std::string( "mod" ) + std::to_string( i ) + ".lmlm",
                                i, "CustomFiles/scripts/missions/rewards.mfk",
                                SelfContainedRewardScript( i ) );
        }
        const RewardComposition overBudget = heavy.Compose( tight );
        CHECK( !overBudget.capacity.withinBudget );
        CHECK( !overBudget.publishable );

        // Two complete mods defining different defaultskin/defaultcar names:
        // lower priority must be emitted first so the higher-priority binding
        // executes last and wins at runtime.
        RewardCatalog defaultsA;
        RewardScript lowDefaults;
        lowDefaults.Parse( RewardLine( "low_skin", "art\\chars\\low_skin_m.p3d",
                                       "skin", "defaultskin", 1 ) + "\n" +
                           RewardLine( "low_car", "art\\cars\\low_car_v.p3d",
                                       "car", "defaultcar", 1 ) );
        RewardScript highDefaults;
        highDefaults.Parse( RewardLine( "high_skin", "art\\chars\\high_skin_m.p3d",
                                        "skin", "defaultskin", 1 ) + "\n" +
                            RewardLine( "high_car", "art\\cars\\high_car_v.p3d",
                                        "car", "defaultcar", 1 ) );
        defaultsA.AddScript( "low.lmlm", 0, "path", lowDefaults );
        defaultsA.AddScript( "high.lmlm", 5, "path", highDefaults );
        const RewardCatalogResult defaultsResult = defaultsA.Build();
        CHECK_EQ( defaultsResult.winners.size(), static_cast< std::size_t >( 4 ) );
        int lowSkinIndex = -1;
        int highSkinIndex = -1;
        int lowCarIndex = -1;
        int highCarIndex = -1;
        for( std::size_t i = 0; i < defaultsResult.winners.size(); ++i )
        {
            const RewardCommand& command = defaultsResult.winners[ i ].command;
            if( command.questType == "defaultskin" )
            {
                if( command.name == "low_skin" ) lowSkinIndex = static_cast< int >( i );
                if( command.name == "high_skin" ) highSkinIndex = static_cast< int >( i );
            }
            if( command.questType == "defaultcar" )
            {
                if( command.name == "low_car" ) lowCarIndex = static_cast< int >( i );
                if( command.name == "high_car" ) highCarIndex = static_cast< int >( i );
            }
        }
        CHECK( lowSkinIndex >= 0 && highSkinIndex > lowSkinIndex );
        CHECK( lowCarIndex >= 0 && highCarIndex > lowCarIndex );
    }

    void TestRewardCapacity()
    {
        using namespace MobileModLoader;

        std::string scriptText;
        for( int i = 0; i < 14; ++i )
        {
            char name[ 16 ];
            std::snprintf( name, sizeof( name ), "s%05d", i );
            scriptText += RewardLine( name, std::string( "art\\chars\\" ) + name + "_m.p3d",
                                      "skin", "forsale", 1, 10, "interior" ) + "\n";
        }
        for( int i = 0; i < 7; ++i )
        {
            char name[ 16 ];
            std::snprintf( name, sizeof( name ), "c%05d", i );
            scriptText += RewardLine( name, std::string( "art\\cars\\" ) + name + "_v.p3d",
                                      "car", "forsale", 2, 10, "gil" ) + "\n";
        }

        RewardScript script;
        script.Parse( scriptText );
        RewardCatalog catalog;
        catalog.AddScript( "capacity.lmlm", 0, "path", script );
        const RewardCatalogResult result = catalog.Build();
        CHECK_EQ( result.stats.publishable, 21u );

        RewardCapacityLimits limits;
        const RewardCapacityUsage usage =
            RewardCapacity::Analyze( result.winners, limits );
        CHECK_EQ( usage.totalRewards, 21u );
        CHECK_EQ( usage.maxPerLevel, 14u );
        CHECK_EQ( usage.busiestLevel, 1 );
        CHECK_EQ( usage.skins, 14u );
        CHECK_EQ( usage.vehicles, 7u );
        CHECK_EQ( usage.maxGalleryPages, 5u );   // ceil(14 / 3)
        CHECK_EQ( usage.maxVehiclePages, 2u );   // ceil(7 / 6)
        CHECK_EQ( usage.saveBits, static_cast< unsigned long long >( 21 ) );
        CHECK( usage.withinBudget );
    }

    void TestModContentRewardScripts()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Scripts\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     "// custom\nBindReward( \"a\", \"a.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" );" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/missions/rewards.mfk",
                                     "// additional\nBindReward( \"b\", \"b.p3d\", \"skin\", \"forsale\", 1, 1, \"interior\" );" } );
        CHECK( writer.Write( dir + "/scripts.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/scripts.lmlm" ), content, error ) );
        CHECK_EQ( static_cast< unsigned int >( content.rewardScripts.size() ), 2u );
        CHECK_EQ( content.blockedFiles, 0u );
        CHECK( content.rewardScriptInfo.status ==
               MobileModLoader::RewardScriptStatus::Readable );
        CHECK( content.rewardScriptInfo.error.empty() );
        for( std::size_t i = 0; i < content.rewardScripts.size(); ++i )
        {
            CHECK( !content.rewardScripts[ i ].text.empty() );
        }

        // A reward script larger than 1 MiB is not read and the content is
        // marked as incomplete instead of silently losing it.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Big\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     std::string( 1024 * 1024 + 1, 'x' ) } );
        CHECK( writer.Write( dir + "/big.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Plain\n" } );
        CHECK( writer.Write( dir + "/plain.lmlm", files ) );

        MobileModLoader::ModContent bigContent;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/big.lmlm" ), bigContent, error ) );
        CHECK( bigContent.rewardScripts.empty() );
        CHECK( bigContent.rewardScriptInfo.status ==
               MobileModLoader::RewardScriptStatus::TooLarge );
        CHECK( !bigContent.rewardScriptInfo.error.empty() );
        CHECK( !bigContent.warnings.empty() );

        // The scan marks the mod partial so the UI does not present it as
        // fully compatible.
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        const MobileModLoader::ModInfo* bigInfo = FindModInfo( manager, "big.lmlm" );
        CHECK( bigInfo != NULL );
        if( bigInfo != NULL )
        {
            CHECK( bigInfo->rewardScripts.status ==
                   MobileModLoader::RewardScriptStatus::TooLarge );
            CHECK( bigInfo->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( bigInfo->capabilities.compatibilityReason.find( "no legibles" ) !=
                   std::string::npos );
        }

        // The build reports readability per mod; the UI thread copies it into
        // ModInfo without touching the other mods.
        CHECK( manager.SetModEnabled( "scripts.lmlm", true ) );
        CHECK( manager.SetModEnabled( "big.lmlm", true ) );
        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        registry.RefreshIfNeeded( manager );
        manager.ApplyRewardScriptStatuses( registry.GetRewardScriptInfo() );

        const MobileModLoader::ModInfo* scriptsInfo =
            FindModInfo( manager, "scripts.lmlm" );
        CHECK( scriptsInfo != NULL );
        if( scriptsInfo != NULL )
        {
            CHECK( scriptsInfo->rewardScripts.status ==
                   MobileModLoader::RewardScriptStatus::Readable );
        }
        const MobileModLoader::ModInfo* bigAfter =
            FindModInfo( manager, "big.lmlm" );
        CHECK( bigAfter != NULL );
        if( bigAfter != NULL )
        {
            CHECK( bigAfter->rewardScripts.status ==
                   MobileModLoader::RewardScriptStatus::TooLarge );
        }
        const MobileModLoader::ModInfo* plainInfo =
            FindModInfo( manager, "plain.lmlm" );
        CHECK( plainInfo != NULL );
        if( plainInfo != NULL )
        {
            CHECK( plainInfo->rewardScripts.status ==
                   MobileModLoader::RewardScriptStatus::Absent );
        }
        manager.SetModsDirectory( std::string() );

        RemoveTree( dir );
    }

    std::string ConstantRewardHasher( const std::string& )
    {
        return std::string( "0123456789abcdef0123456789abcdef" );
    }

    MobileModLoader::StableRewardId MakeStableRewardId( const std::string& mod,
                                                         const std::string& name,
                                                         const std::string& type,
                                                         int level )
    {
        std::string error;
        return MobileModLoader::StableRewardIdFactory::Create(
            MobileModLoader::RewardIdentity( mod, name, type, level ), error );
    }

    MobileModLoader::SaveIdentity MakeTestSaveIdentity( bool strong,
                                                        const std::string& salt )
    {
        MobileModLoader::SaveIdentity save;
        save.magicNumber = MobileModLoader::RewardSaveValidator::kSaveGameMagicNumber;
        save.year = 2026;
        save.month = 12;
        save.day = 15;
        save.hour = 10;
        save.minute = 30;
        save.second = 0;
        save.level = 1;
        save.mission = 3;
        save.fileSize = 7140;
        if( strong )
        {
            save.hasContentDigest = true;
            save.contentDigest = MobileModLoader::Sha256::HashString( "save-" + salt );
        }
        return save;
    }

    std::string FingerprintFor( const MobileModLoader::SaveIdentity& save,
                                bool strong )
    {
        std::string fingerprint;
        std::string error;
        MobileModLoader::RewardSaveValidator::ComputeFingerprint(
            save, strong, fingerprint, error );
        return fingerprint;
    }

    std::string ReadBinaryFile( const std::string& path )
    {
        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        return std::string( std::istreambuf_iterator< char >( input ),
                            std::istreambuf_iterator< char >() );
    }

    void SetSidecarU16( std::string& bytes, std::size_t offset,
                        std::uint16_t value )
    {
        bytes[ offset ] = static_cast< char >( value & 0xFF );
        bytes[ offset + 1 ] = static_cast< char >( ( value >> 8 ) & 0xFF );
    }

    void SetSidecarU32( std::string& bytes, std::size_t offset,
                        std::uint32_t value )
    {
        bytes[ offset ] = static_cast< char >( value & 0xFF );
        bytes[ offset + 1 ] = static_cast< char >( ( value >> 8 ) & 0xFF );
        bytes[ offset + 2 ] = static_cast< char >( ( value >> 16 ) & 0xFF );
        bytes[ offset + 3 ] = static_cast< char >( ( value >> 24 ) & 0xFF );
    }

    std::uint32_t ReadSidecarU32( const std::string& bytes, std::size_t offset )
    {
        std::uint32_t value = static_cast< unsigned char >( bytes[ offset ] );
        value |= static_cast< std::uint32_t >(
                     static_cast< unsigned char >( bytes[ offset + 1 ] ) ) << 8;
        value |= static_cast< std::uint32_t >(
                     static_cast< unsigned char >( bytes[ offset + 2 ] ) ) << 16;
        value |= static_cast< std::uint32_t >(
                     static_cast< unsigned char >( bytes[ offset + 3 ] ) ) << 24;
        return value;
    }

    void RefreshSidecarCrc( std::string& bytes )
    {
        if( bytes.size() < 68 )
        {
            return;
        }
        SetSidecarU32( bytes, 44, 0 );
        const std::uint32_t crc = MobileModLoader::RewardSaveSerializer::Crc32(
            bytes.substr( 0, bytes.size() - 4 ) );
        SetSidecarU32( bytes, 44, crc );
        SetSidecarU32( bytes, bytes.size() - 4, crc );
    }

    class StageFailure : public MobileModLoader::RewardSaveFaultInjector
    {
    public:
        explicit StageFailure( MobileModLoader::RewardSaveWriteStage stage )
            : m_Stage( stage )
        {
        }

        virtual bool ShouldFail( MobileModLoader::RewardSaveWriteStage stage )
        {
            return stage == m_Stage;
        }

    private:
        MobileModLoader::RewardSaveWriteStage m_Stage;
    };

    void TestStableRewardId()
    {
        using namespace MobileModLoader;

        std::string error;
        const RewardIdentity homer( "MoreCostumes", "h_work", "skin", 1 );
        const StableRewardId id1 = StableRewardIdFactory::Create( homer, error );
        CHECK( id1.IsValid() );
        CHECK_EQ( id1.GetCanonicalKey(),
                  std::string( "mml1|mod=morecostumes|reward=h_work|type=skin|level=1" ) );
        // Independently computed with Python hashlib (SHA-256, 128-bit cut).
        CHECK_EQ( id1.GetValue(), std::string( "1a0f822b9bf7fa0fabfb280e16a68303" ) );

        // Case and whitespace do not change the identity.
        const RewardIdentity homerAgain( " morecostumes ", "H_WORK", "SKIN", 1 );
        CHECK( StableRewardIdFactory::Create( homerAgain, error ) == id1 );

        // Different name, level, mod or type produce different ids.
        CHECK( MakeStableRewardId( "MoreCostumes", "h_ice", "skin", 1 ) != id1 );
        CHECK( MakeStableRewardId( "MoreCostumes", "h_work", "skin", 2 ) != id1 );
        CHECK( MakeStableRewardId( "OtherMod", "h_work", "skin", 1 ) != id1 );
        CHECK( MakeStableRewardId( "MoreCostumes", "h_work", "car", 1 ) != id1 );

        // Real rewards from the analysed mods (golden, Python hashlib).
        CHECK_EQ( MakeStableRewardId( "HomerPack2", "h_fat", "skin", 7 ).GetValue(),
                  std::string( "7ddc08fe477aeeb7c50f64ed05154808" ) );
        CHECK_EQ( MakeStableRewardId( "Lenny and Carl's Cars", "lenny_v", "car", 1 )
                      .GetValue(),
                  std::string( "0cf0263283b002906f636164c4b08b57" ) );
        CHECK_EQ( MakeStableRewardId( "The Homer Pack", "def_skin", "skin", 1 )
                      .GetValue(),
                  std::string( "6ae05b22b29a877392630400be158cb6" ) );

        // Mod identity: InternalName wins; otherwise the stem, ignoring the path.
        std::string mod;
        CHECK( StableRewardIdFactory::ModIdentity( "MoreCostumes", "/x/y/Other.lmlm",
                                                   mod, error ) );
        CHECK_EQ( mod, std::string( "morecostumes" ) );
        CHECK( StableRewardIdFactory::ModIdentity( "", "/x/y/More Costumes.lmlm",
                                                   mod, error ) );
        CHECK_EQ( mod, std::string( "more costumes" ) );
        CHECK( StableRewardIdFactory::ModIdentity( "", "C:\\Mods\\More Costumes.lmlm",
                                                   mod, error ) );
        CHECK_EQ( mod, std::string( "more costumes" ) );

        // Invalid or incomplete data.
        CHECK( !MakeStableRewardId( "", "h_work", "skin", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "", "skin", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "h_work", "", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "h_work", "skin", 0 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "h_work", "skin", 8 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "h work", "skin", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "ñandú", "skin", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "mod", "h_work_really_long", "skin", 1 ).IsValid() );
        CHECK( !MakeStableRewardId( "bad|mod", "h_work", "skin", 1 ).IsValid() );

        // UTF-8 in the mod identity is preserved byte-wise and deterministic.
        const RewardIdentity utf8( "Modo Ñ", "h_work", "skin", 1 );
        const StableRewardId u1 = StableRewardIdFactory::Create( utf8, error );
        CHECK( u1.IsValid() );
        CHECK_EQ( u1.GetCanonicalKey().substr( 0, 11 ), std::string( "mml1|mod=mo" ) );
        CHECK_EQ( u1.GetValue(), StableRewardIdFactory::Create( utf8, error ).GetValue() );

        // Registry: add, logical duplicate, truncated collision and invalid.
        StableRewardId out;
        StableRewardIdRegistry registry;
        CHECK( registry.Insert( homer, out, error ) ==
               StableRewardIdRegistry::InsertResult::Added );
        CHECK( registry.Insert( homerAgain, out, error ) ==
               StableRewardIdRegistry::InsertResult::SameIdentity );
        CHECK_EQ( registry.Size(), static_cast< std::size_t >( 1 ) );

        CHECK( registry.Insert( RewardIdentity( "MoreCostumes", "h_ice", "skin", 1 ),
                                out, error ) ==
               StableRewardIdRegistry::InsertResult::Added );
        CHECK_EQ( registry.Size(), static_cast< std::size_t >( 2 ) );

        // An injected hasher forces two different keys into the same id.
        StableRewardIdRegistry collidingRegistry( ConstantRewardHasher );
        CHECK( collidingRegistry.Insert( homer, out, error ) ==
               StableRewardIdRegistry::InsertResult::Added );
        CHECK( collidingRegistry.Insert( RewardIdentity( "Other", "h_ice", "skin", 1 ),
                                         out, error ) ==
               StableRewardIdRegistry::InsertResult::Collision );
        CHECK( error.find( "collision" ) != std::string::npos );
        CHECK_EQ( collidingRegistry.Size(), static_cast< std::size_t >( 1 ) );

        CHECK( registry.Insert( RewardIdentity( "", "", "", 0 ), out, error ) ==
               StableRewardIdRegistry::InsertResult::Invalid );
    }

    void TestRewardSaveSerializer()
    {
        using namespace MobileModLoader;

        CHECK_EQ( RewardSaveSerializer::Crc32( "123456789" ),
                  static_cast< std::uint32_t >( 0xCBF43926u ) );

        std::string error;
        const StableRewardId a = MakeStableRewardId( "MoreCostumes", "h_work", "skin", 1 );
        const StableRewardId b = MakeStableRewardId( "HomerPack2", "h_fat", "skin", 7 );
        const StableRewardId c = MakeStableRewardId( "The Homer Pack", "def_skin", "skin", 1 );
        const SaveIdentity save = MakeTestSaveIdentity( false, "serializer" );
        const std::string fingerprint = FingerprintFor( save, false );

        RewardSaveData empty;
        empty.saveFingerprint = fingerprint;
        std::string bytes;
        CHECK( RewardSaveSerializer::Serialize( empty, bytes, error ) );
        CHECK_EQ( bytes.size(), RewardSaveSerializer::kHeaderSize +
                                RewardSaveSerializer::kFooterSize );
        RewardSaveDecodeResult decoded = RewardSaveSerializer::Deserialize( bytes );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.data.records.size(), static_cast< std::size_t >( 0 ) );
        CHECK_EQ( decoded.data.saveFingerprint, fingerprint );

        RewardSaveData one;
        one.saveFingerprint = fingerprint;
        one.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        CHECK( RewardSaveSerializer::Serialize( one, bytes, error ) );
        decoded = RewardSaveSerializer::Deserialize( bytes );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.data.records.size(), static_cast< std::size_t >( 1 ) );
        CHECK( decoded.data.records[ 0 ].id == a );
        CHECK( decoded.data.records[ 0 ].state == RewardPurchaseState::Purchased );

        RewardSaveData several;
        several.saveFingerprint = fingerprint;
        several.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Locked ) );
        several.records.push_back( RewardSaveRecord( b, RewardPurchaseState::Unlocked ) );
        several.records.push_back( RewardSaveRecord( c, RewardPurchaseState::Purchased ) );
        std::string forward;
        CHECK( RewardSaveSerializer::Serialize( several, forward, error ) );

        RewardSaveData reversed = several;
        std::reverse( reversed.records.begin(), reversed.records.end() );
        std::string backward;
        CHECK( RewardSaveSerializer::Serialize( reversed, backward, error ) );
        CHECK_EQ( forward, backward );

        decoded = RewardSaveSerializer::Deserialize( forward );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.data.records.size(), static_cast< std::size_t >( 3 ) );
        CHECK( decoded.data.records[ 0 ].id == a );
        CHECK( decoded.data.records[ 1 ].id == c );
        CHECK( decoded.data.records[ 2 ].id == b );
        CHECK( decoded.data.records[ 0 ].state == RewardPurchaseState::Locked );
        CHECK( decoded.data.records[ 1 ].state == RewardPurchaseState::Purchased );
        CHECK( decoded.data.records[ 2 ].state == RewardPurchaseState::Unlocked );

        RewardSaveData many;
        many.saveFingerprint = fingerprint;
        for ( int i = 0; i < 500; ++i )
        {
            many.records.push_back( RewardSaveRecord(
                MakeStableRewardId( "bulk", "r" + std::to_string( i ), "skin",
                                    ( i % 7 ) + 1 ),
                static_cast< RewardPurchaseState >( i % 3 ) ) );
        }
        std::string manyBytes;
        CHECK( RewardSaveSerializer::Serialize( many, manyBytes, error ) );
        decoded = RewardSaveSerializer::Deserialize( manyBytes );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.data.records.size(), static_cast< std::size_t >( 500 ) );

        RewardSaveData duplicate;
        duplicate.saveFingerprint = fingerprint;
        duplicate.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        duplicate.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Unlocked ) );
        CHECK( !RewardSaveSerializer::Serialize( duplicate, bytes, error ) );

        RewardSaveData opaque;
        opaque.saveFingerprint = fingerprint;
        std::string futureRecord( 1, static_cast< char >( 0x40 ) );
        futureRecord += "future-value";
        opaque.opaqueEntryRecords.push_back( futureRecord );
        CHECK( RewardSaveSerializer::Serialize( opaque, bytes, error ) );
        decoded = RewardSaveSerializer::Deserialize( bytes );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.data.opaqueEntryRecords.size(), static_cast< std::size_t >( 1 ) );
        CHECK_EQ( decoded.data.opaqueEntryRecords[ 0 ], futureRecord );
        const std::string opaqueBytes = bytes;

        RewardSaveData emptyOpaque;
        emptyOpaque.saveFingerprint = fingerprint;
        emptyOpaque.opaqueEntryRecords.push_back( std::string() );
        CHECK( !RewardSaveSerializer::Serialize( emptyOpaque, bytes, error ) );

        // Structural rejections.
        CHECK( RewardSaveSerializer::Deserialize( std::string() ).status ==
               RewardSaveDecodeStatus::Empty );
        CHECK( RewardSaveSerializer::Deserialize( "short" ).status ==
               RewardSaveDecodeStatus::TooSmall );

        std::string mutated = forward;
        mutated[ 0 ] = 'X';
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::BadMagic );

        mutated = forward;
        SetSidecarU16( mutated, 4, 2 );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::UnsupportedVersion );

        mutated = forward;
        SetSidecarU32( mutated, 8, 2 );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::UnsupportedFlags );

        mutated = forward;
        SetSidecarU16( mutated, 6, 32 );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::BadHeader );

        mutated = forward;
        SetSidecarU32( mutated, 48, static_cast< std::uint32_t >( mutated.size() + 1 ) );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::SizeMismatch );

        mutated = forward;
        mutated[ 70 ] = static_cast< char >( mutated[ 70 ] ^ 0x01 );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::BadCrc );

        mutated = forward;
        mutated += "x";
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::SizeMismatch );

        mutated = forward;
        mutated[ 67 ] = static_cast< char >( 31 ); // dictionary id length
        RefreshSidecarCrc( mutated );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::BadRecord );

        mutated = forward;
        const std::uint32_t dictionaryBytes = ReadSidecarU32( mutated, 32 );
        const std::size_t entryStart = RewardSaveSerializer::kHeaderSize + dictionaryBytes;
        mutated[ entryStart + 5 ] =
            mutated[ entryStart + 5 ] == 'a' ? 'b' : 'a';
        RefreshSidecarCrc( mutated );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::BadRecord );

        mutated = opaqueBytes;
        const std::size_t opaqueEntryStart = RewardSaveSerializer::kHeaderSize;
        CHECK( mutated.size() > opaqueEntryStart + 2 );
        mutated[ opaqueEntryStart + 2 ] = static_cast< char >( 0x81 );
        RefreshSidecarCrc( mutated );
        CHECK( RewardSaveSerializer::Deserialize( mutated ).status ==
               RewardSaveDecodeStatus::UnsupportedCriticalRecord );
    }

    void TestRewardSaveValidator()
    {
        using namespace MobileModLoader;

        std::string error;
        const SaveIdentity metadata = MakeTestSaveIdentity( false, "validator" );
        const SaveIdentity strong = MakeTestSaveIdentity( true, "validator" );

        const std::string metadataFingerprint =
            FingerprintFor( metadata, false );
        const std::string strongFingerprint = FingerprintFor( strong, true );
        CHECK_EQ( metadataFingerprint.size(), static_cast< std::size_t >( 32 ) );
        CHECK( metadataFingerprint != strongFingerprint );
        CHECK_EQ( FingerprintFor( metadata, false ), metadataFingerprint );

        SaveIdentity changed = strong;
        changed.second = 1;
        CHECK( FingerprintFor( changed, true ) != strongFingerprint );

        SaveIdentity invalid = strong;
        invalid.magicNumber = 1;
        CHECK( !RewardSaveValidator::ValidateIdentity( invalid, error ) );
        invalid = strong;
        invalid.month = 0;
        CHECK( !RewardSaveValidator::ValidateIdentity( invalid, error ) );
        invalid = strong;
        invalid.fileSize = 0;
        CHECK( !RewardSaveValidator::ValidateIdentity( invalid, error ) );
        invalid = strong;
        invalid.contentDigest = "not-hex";
        CHECK( !RewardSaveValidator::ValidateIdentity( invalid, error ) );

        RewardSaveData data;
        data.strongSaveBinding = true;
        data.saveFingerprint = strongFingerprint;
        CHECK( RewardSaveValidator::ValidateData( data, error ) );
        CHECK( RewardSaveValidator::CompareBinding( data, strong, error ) ==
               RewardSaveBindingResult::Match );

        SaveIdentity withoutDigest = strong;
        withoutDigest.hasContentDigest = false;
        withoutDigest.contentDigest.clear();
        CHECK( RewardSaveValidator::CompareBinding( data, withoutDigest, error ) ==
               RewardSaveBindingResult::Unverifiable );

        SaveIdentity otherStrong = MakeTestSaveIdentity( true, "other" );
        CHECK( RewardSaveValidator::CompareBinding( data, otherStrong, error ) ==
               RewardSaveBindingResult::Mismatch );

        data.strongSaveBinding = false;
        data.saveFingerprint = metadataFingerprint;
        CHECK( RewardSaveValidator::CompareBinding( data, metadata, error ) ==
               RewardSaveBindingResult::Match );
        CHECK( RewardSaveValidator::CompareBinding( data, strong, error ) ==
               RewardSaveBindingResult::Match );
        SaveIdentity otherMetadata = metadata;
        otherMetadata.fileSize = 9999;
        CHECK( RewardSaveValidator::CompareBinding( data, otherMetadata, error ) ==
               RewardSaveBindingResult::Mismatch );

        const StableRewardId a = MakeStableRewardId( "MoreCostumes", "h_work", "skin", 1 );
        const StableRewardId b = MakeStableRewardId( "HomerPack2", "h_fat", "skin", 7 );
        data.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        data.records.push_back( RewardSaveRecord( b, RewardPurchaseState::Unlocked ) );
        CHECK( RewardSaveValidator::ValidateData( data, error ) );

        RewardSaveData duplicate = data;
        duplicate.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Locked ) );
        CHECK( !RewardSaveValidator::ValidateData( duplicate, error ) );

        RewardSaveData badState = data;
        badState.records[ 0 ].state =
            static_cast< RewardPurchaseState >( 3 );
        CHECK( !RewardSaveValidator::ValidateData( badState, error ) );

        RewardSaveData badFingerprint = data;
        badFingerprint.saveFingerprint = "abc";
        CHECK( !RewardSaveValidator::ValidateData( badFingerprint, error ) );

        const std::string bogusCanonical = "not-a-canonical-key";
        const std::string bogusHash =
            Sha256::HashString( bogusCanonical ).substr( 0, 32 );
        StableRewardId bogus;
        CHECK( StableRewardIdFactory::Restore( bogusHash, bogusCanonical, bogus ) );
        RewardSaveData badCanonical;
        badCanonical.saveFingerprint = metadataFingerprint;
        badCanonical.records.push_back(
            RewardSaveRecord( bogus, RewardPurchaseState::Purchased ) );
        CHECK( !RewardSaveValidator::ValidateData( badCanonical, error ) );

        StableRewardId rejected;
        CHECK( !StableRewardIdFactory::Restore(
            "00000000000000000000000000000000",
            "mml1|mod=x|reward=y|type=skin|level=1", rejected ) );
        CHECK( !rejected.IsValid() );

        RewardSaveData badOpaque;
        badOpaque.saveFingerprint = metadataFingerprint;
        badOpaque.opaqueEntryRecords.push_back(
            std::string( 1, static_cast< char >( 0x81 ) ) );
        CHECK( !RewardSaveValidator::ValidateData( badOpaque, error ) );
    }

    void TestRewardSaveStore()
    {
        using namespace MobileModLoader;

        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        const std::string savePath = dir + "/SaveGame01.sav";
        const std::string sidecarPath = RewardSaveStore::SidecarPathForSave( savePath );
        CHECK_EQ( sidecarPath, savePath + ".mmlext" );
        CHECK_EQ( RewardSaveStore::SidecarPathForSave( sidecarPath ), sidecarPath );
        CHECK( RewardSaveStore::SidecarPathForSave( "" ).empty() );

        const SaveIdentity save = MakeTestSaveIdentity( true, "store" );
        const SaveIdentity saveOther = MakeTestSaveIdentity( true, "store-other" );
        const SaveIdentity metadata = MakeTestSaveIdentity( false, "store" );

        const StableRewardId a = MakeStableRewardId( "MoreCostumes", "h_work", "skin", 1 );
        const StableRewardId b = MakeStableRewardId( "HomerPack2", "h_fat", "skin", 7 );
        const StableRewardId c = MakeStableRewardId( "The Homer Pack", "def_skin", "skin", 1 );
        const StableRewardId d = MakeStableRewardId( "Lenny and Carl's Cars", "lenny_v", "car", 1 );

        RewardSaveStoreOptions options;
        RewardSaveStore store( sidecarPath, options );
        RewardSaveLoadResult loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Missing );

        RewardSaveData first;
        first.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        first.records.push_back( RewardSaveRecord( b, RewardPurchaseState::Unlocked ) );
        RewardSaveWriteResult written = store.Save( first, save );
        CHECK( written.success );
        CHECK( written.committed );
        CHECK( !written.backupCreated );
        CHECK( RewardSaveRecovery::Exists( sidecarPath ) );
        CHECK( !RewardSaveRecovery::Exists(
            RewardSaveRecovery::TemporaryPath( sidecarPath ) ) );

        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK( loaded.HasUsableData() );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( loaded.data.strongSaveBinding );
        CHECK_EQ( loaded.data.saveFingerprint.size(), static_cast< std::size_t >( 32 ) );

        RewardSaveData second;
        second.records.push_back( RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        second.records.push_back( RewardSaveRecord( c, RewardPurchaseState::Purchased ) );
        written = store.Save( second, save );
        CHECK( written.success );
        CHECK( written.backupCreated );
        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( loaded.data.records[ 0 ].id == a );
        CHECK( loaded.data.records[ 1 ].id == c );

        // Corrupt main + valid backup.
        const std::string goodMain = ReadBinaryFile( sidecarPath );
        CHECK( WriteFile( sidecarPath, goodMain.substr( 0, goodMain.size() / 2 ) ) );
        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::RecoveredFromBackup );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( loaded.data.records[ 0 ].id == a );
        CHECK( loaded.data.records[ 1 ].id == b );
        CHECK( !loaded.quarantinedPath.empty() );
        CHECK( RewardSaveRecovery::Exists( loaded.quarantinedPath ) );
        CHECK( !RewardSaveRecovery::Exists( sidecarPath ) );

        // Main missing, backup valid.
        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::RecoveredFromBackup );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );

        // A new save after recovery keeps the old backup but does not create
        // another one (there is no valid main to back up).
        RewardSaveData third;
        third.records.push_back( RewardSaveRecord( d, RewardPurchaseState::Purchased ) );
        written = store.Save( third, save );
        CHECK( written.success );
        CHECK( !written.backupCreated );
        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 1 ) );
        CHECK( loaded.data.records[ 0 ].id == d );

        // Abandoned temporary file next to a valid main is discarded.
        CHECK( WriteFile( RewardSaveRecovery::TemporaryPath( sidecarPath ), "garbage" ) );
        loaded = store.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 1 ) );
        CHECK( !RewardSaveRecovery::Exists(
            RewardSaveRecovery::TemporaryPath( sidecarPath ) ) );

        // Temporary recovery when main and backup are absent.
        const std::string tempDir = MakeTempDir();
        const std::string tempSidecar = tempDir + "/Slot.sav.mmlext";
        RewardSaveData temporaryData;
        temporaryData.strongSaveBinding = true;
        temporaryData.saveFingerprint = FingerprintFor( save, true );
        temporaryData.records.push_back(
            RewardSaveRecord( a, RewardPurchaseState::Purchased ) );
        std::string temporaryBytes;
        std::string error;
        CHECK( RewardSaveSerializer::Serialize( temporaryData, temporaryBytes, error ) );
        CHECK( WriteFile( RewardSaveRecovery::TemporaryPath( tempSidecar ),
                          temporaryBytes ) );
        RewardSaveStore temporaryStore( tempSidecar, options );
        loaded = temporaryStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::RecoveredFromTemporary );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 1 ) );
        CHECK( !RewardSaveRecovery::Exists( tempSidecar ) );
        CHECK( RewardSaveRecovery::Exists(
            RewardSaveRecovery::TemporaryPath( tempSidecar ) ) );

        // Empty, bad CRC and unknown version.
        const std::string emptyDir = MakeTempDir();
        const std::string emptySidecar = emptyDir + "/Empty.sav.mmlext";
        CHECK( WriteFile( emptySidecar, "" ) );
        RewardSaveStore emptyStore( emptySidecar, options );
        loaded = emptyStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Corrupt );
        CHECK( !loaded.quarantinedPath.empty() );

        const std::string crcDir = MakeTempDir();
        const std::string crcSidecar = crcDir + "/Crc.sav.mmlext";
        RewardSaveStore crcStore( crcSidecar, options );
        CHECK( crcStore.Save( first, save ).success );
        std::string crcBytes = ReadBinaryFile( crcSidecar );
        CHECK( crcBytes.size() > 70 );
        crcBytes[ 70 ] = static_cast< char >( crcBytes[ 70 ] ^ 0x01 );
        CHECK( WriteFile( crcSidecar, crcBytes ) );
        loaded = crcStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Corrupt );
        CHECK( !loaded.quarantinedPath.empty() );

        const std::string versionDir = MakeTempDir();
        const std::string versionSidecar = versionDir + "/Version.sav.mmlext";
        RewardSaveStore versionStore( versionSidecar, options );
        CHECK( versionStore.Save( first, save ).success );
        std::string versionBytes = ReadBinaryFile( versionSidecar );
        SetSidecarU16( versionBytes, 4, 2 );
        CHECK( WriteFile( versionSidecar, versionBytes ) );
        loaded = versionStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::UnsupportedVersion );
        CHECK_EQ( ReadBinaryFile( versionSidecar ), versionBytes );
        CHECK( loaded.quarantinedPath.empty() );

        // Unknown critical record must not be downgraded or rewritten.
        const std::string criticalDir = MakeTempDir();
        const std::string criticalSidecar = criticalDir + "/Critical.sav.mmlext";
        RewardSaveData criticalData;
        criticalData.strongSaveBinding = true;
        criticalData.saveFingerprint = FingerprintFor( save, true );
        std::string future( 1, static_cast< char >( 0x40 ) );
        future += "future";
        criticalData.opaqueEntryRecords.push_back( future );
        std::string criticalBytes;
        CHECK( RewardSaveSerializer::Serialize( criticalData, criticalBytes, error ) );
        const std::uint32_t criticalDictBytes = ReadSidecarU32( criticalBytes, 32 );
        const std::size_t criticalEntry = RewardSaveSerializer::kHeaderSize + criticalDictBytes;
        criticalBytes[ criticalEntry + 2 ] = static_cast< char >( 0x81 );
        RefreshSidecarCrc( criticalBytes );
        CHECK( WriteFile( criticalSidecar, criticalBytes ) );
        RewardSaveStore criticalStore( criticalSidecar, options );
        loaded = criticalStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::UnsupportedCriticalRecord );
        CHECK_EQ( ReadBinaryFile( criticalSidecar ), criticalBytes );

        // A sidecar bound to another save is never used or overwritten by default.
        const std::string mismatchDir = MakeTempDir();
        const std::string mismatchSidecar = mismatchDir + "/Mismatch.sav.mmlext";
        RewardSaveStore mismatchStore( mismatchSidecar, options );
        CHECK( mismatchStore.Save( first, save ).success );
        const std::string mismatchBytes = ReadBinaryFile( mismatchSidecar );
        loaded = mismatchStore.Load( saveOther );
        CHECK( loaded.status == RewardSaveLoadStatus::SaveMismatch );
        CHECK_EQ( ReadBinaryFile( mismatchSidecar ), mismatchBytes );
        written = mismatchStore.Save( first, saveOther );
        CHECK( !written.success );
        CHECK( written.error.find( "another save" ) != std::string::npos );
        CHECK_EQ( ReadBinaryFile( mismatchSidecar ), mismatchBytes );

        RewardSaveStoreOptions replaceOptions = options;
        replaceOptions.allowReplaceMismatchedSidecar = true;
        RewardSaveStore replaceStore( mismatchSidecar, replaceOptions );
        written = replaceStore.Save( third, saveOther );
        CHECK( written.success );
        CHECK( !written.quarantinedPath.empty() );
        CHECK( RewardSaveRecovery::Exists( written.quarantinedPath ) );
        loaded = replaceStore.Load( saveOther );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 1 ) );

        // A strong sidecar cannot be verified with metadata only.
        const std::string strongDir = MakeTempDir();
        const std::string strongSidecar = strongDir + "/Strong.sav.mmlext";
        RewardSaveStore strongStore( strongSidecar, options );
        CHECK( strongStore.Save( first, save ).success );
        loaded = strongStore.Load( metadata );
        CHECK( loaded.status == RewardSaveLoadStatus::SaveUnverifiable );
        written = strongStore.Save( first, metadata );
        CHECK( !written.success );

        // Metadata-only sidecars remain usable by a caller that later reads
        // the content digest, and are still rejected for another save.
        const std::string metadataDir = MakeTempDir();
        const std::string metadataSidecar = metadataDir + "/Metadata.sav.mmlext";
        RewardSaveStore metadataStore( metadataSidecar, options );
        CHECK( metadataStore.Save( first, metadata ).success );
        loaded = metadataStore.Load( metadata );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK( !loaded.data.strongSaveBinding );
        loaded = metadataStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        SaveIdentity otherMetadata = metadata;
        otherMetadata.minute = 31;
        loaded = metadataStore.Load( otherMetadata );
        CHECK( loaded.status == RewardSaveLoadStatus::SaveMismatch );

        // Fault injection at each transaction stage.
        const auto stageTest = [ & ]( RewardSaveWriteStage stage, bool expectCommitted ) {
            const std::string stageDir = MakeTempDir();
            const std::string stageSidecar = stageDir + "/Stage.sav.mmlext";
            RewardSaveStore stageStore( stageSidecar, options );
            CHECK( stageStore.Save( first, save ).success );

            RewardSaveStoreOptions failing = options;
            StageFailure injector( stage );
            failing.faultInjector = &injector;
            RewardSaveStore failingStore( stageSidecar, failing );
            const RewardSaveWriteResult failure = failingStore.Save( second, save );
            CHECK( !failure.success );
            CHECK_EQ( failure.committed, expectCommitted );

            const RewardSaveLoadResult after = stageStore.Load( save );
            CHECK( after.IsLoaded() );
            RemoveTree( stageDir );
            return after;
        };

        const RewardSaveLoadResult beforeTempWrite =
            stageTest( RewardSaveWriteStage::BeforeTemporaryWrite, false );
        CHECK_EQ( beforeTempWrite.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( beforeTempWrite.data.records[ 1 ].id == b );

        const RewardSaveLoadResult afterTempWrite =
            stageTest( RewardSaveWriteStage::AfterTemporaryWrite, false );
        CHECK_EQ( afterTempWrite.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( afterTempWrite.data.records[ 1 ].id == b );

        const RewardSaveLoadResult afterTempSync =
            stageTest( RewardSaveWriteStage::AfterTemporarySync, false );
        CHECK_EQ( afterTempSync.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( afterTempSync.data.records[ 1 ].id == b );

        const RewardSaveLoadResult beforeBackup =
            stageTest( RewardSaveWriteStage::BeforeBackupWrite, false );
        CHECK_EQ( beforeBackup.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( beforeBackup.data.records[ 1 ].id == b );

        const RewardSaveLoadResult afterBackup =
            stageTest( RewardSaveWriteStage::AfterBackupWrite, false );
        CHECK_EQ( afterBackup.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( afterBackup.data.records[ 1 ].id == b );

        const RewardSaveLoadResult beforeRename =
            stageTest( RewardSaveWriteStage::BeforeRename, false );
        CHECK_EQ( beforeRename.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( beforeRename.data.records[ 1 ].id == b );

        const RewardSaveLoadResult afterRename =
            stageTest( RewardSaveWriteStage::AfterRename, true );
        CHECK_EQ( afterRename.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( afterRename.data.records[ 1 ].id == c );

        const RewardSaveLoadResult beforeDirSync =
            stageTest( RewardSaveWriteStage::BeforeDirectorySync, true );
        CHECK_EQ( beforeDirSync.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( beforeDirSync.data.records[ 1 ].id == c );

        const RewardSaveLoadResult afterDirSync =
            stageTest( RewardSaveWriteStage::AfterDirectorySync, true );
        CHECK_EQ( afterDirSync.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( afterDirSync.data.records[ 1 ].id == c );

        // Simulated Android storage: directory fsync unavailable, file write
        // still succeeds and is reported separately.
        const std::string androidDir = MakeTempDir();
        const std::string androidSidecar = androidDir + "/Android.sav.mmlext";
        RewardSaveStoreOptions androidOptions = options;
        androidOptions.enableDirectorySync = false;
        RewardSaveStore androidStore( androidSidecar, androidOptions );
        written = androidStore.Save( first, save );
        CHECK( written.success );
        CHECK( !written.directorySynced );

        // Both main and backup corrupt: nothing valid is overwritten.
        const std::string bothDir = MakeTempDir();
        const std::string bothSidecar = bothDir + "/Both.sav.mmlext";
        RewardSaveStore bothStore( bothSidecar, options );
        CHECK( bothStore.Save( first, save ).success );
        CHECK( bothStore.Save( second, save ).success );
        const std::string backupPath = RewardSaveRecovery::BackupPath( bothSidecar );
        CHECK( WriteFile( backupPath, "corrupt backup" ) );
        loaded = bothStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );
        CHECK( WriteFile( bothSidecar, "corrupt main" ) );
        loaded = bothStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Corrupt );
        CHECK( RewardSaveRecovery::Exists( backupPath ) );
        CHECK( !loaded.quarantinedPath.empty() );
        CHECK( RewardSaveRecovery::Exists( loaded.quarantinedPath ) );

        // Unknown ids and states survive a round trip.
        const std::string unknownDir = MakeTempDir();
        const std::string unknownSidecar = unknownDir + "/Unknown.sav.mmlext";
        RewardSaveStore unknownStore( unknownSidecar, options );
        const StableRewardId ghost =
            MakeStableRewardId( "ghost-mod", "gone_reward", "fe_toy", 3 );
        RewardSaveData unknownData;
        unknownData.records.push_back(
            RewardSaveRecord( ghost, RewardPurchaseState::Purchased ) );
        unknownData.records.push_back(
            RewardSaveRecord( a, RewardPurchaseState::Locked ) );
        CHECK( unknownStore.Save( unknownData, save ).success );
        loaded = unknownStore.Load( save );
        CHECK( loaded.status == RewardSaveLoadStatus::Loaded );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );
        bool sawA = false;
        bool sawGhost = false;
        for ( std::size_t i = 0; i < loaded.data.records.size(); ++i )
        {
            sawA = sawA || loaded.data.records[ i ].id == a;
            sawGhost = sawGhost || loaded.data.records[ i ].id == ghost;
        }
        CHECK( sawA );
        CHECK( sawGhost );

        // Switching off a mod does not delete its records: the store has no
        // catalog knowledge and preserves every id it reads.
        loaded = unknownStore.Load( save );
        CHECK_EQ( loaded.data.records.size(), static_cast< std::size_t >( 2 ) );

        RemoveTree( dir );
        RemoveTree( tempDir );
        RemoveTree( emptyDir );
        RemoveTree( crcDir );
        RemoveTree( versionDir );
        RemoveTree( criticalDir );
        RemoveTree( mismatchDir );
        RemoveTree( strongDir );
        RemoveTree( metadataDir );
        RemoveTree( androidDir );
        RemoveTree( bothDir );
        RemoveTree( unknownDir );
    }

    void TestForceOverrideOrder()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Force Override\nForceOverride=1\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.bin", "FORCE" } );
        files.push_back( ArchiveFile{ "Resources/force.lua",
            "Output(\"FORCE_HANDLER\")\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathHandlers]\n"
            "art\\\\both.bin=Resources/force.lua\n" } );
        CHECK( writer.Write( dir + "/a_force.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Later Alphabetically\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.bin", "LATER" } );
        files.push_back( ArchiveFile{ "Resources/later.lua",
            "Output(\"LATER_HANDLER\")\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathHandlers]\n"
            "art\\\\both.bin=Resources/later.lua\n" } );
        CHECK( writer.Write( dir + "/z_later.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a_force.lmlm", true ) );
        CHECK( manager.SetModEnabled( "z_later.lmlm", true ) );

        // ForceOverride=1 moves the mod after z_later despite its name and
        // despite an explicit load order that puts it first.
        std::vector< std::string > order = manager.GetEffectiveLoadOrder();
        CHECK_EQ( order.size(), static_cast< std::size_t >( 2 ) );
        if( order.size() == 2 )
        {
            CHECK_EQ( order[ 0 ], std::string( "z_later.lmlm" ) );
            CHECK_EQ( order[ 1 ], std::string( "a_force.lmlm" ) );
        }
        CHECK( manager.SetLoadOrder( { "a_force.lmlm", "z_later.lmlm" } ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        MobileModLoader::RefreshResult result = registry.RefreshIfNeeded( manager );
        CHECK( result == MobileModLoader::RefreshResult::Published ||
               result == MobileModLoader::RefreshResult::Unchanged );
        MobileModLoader::VfsFile winner;
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.bin", winner ) );
        CHECK_EQ( winner.modFileName, std::string( "a_force.lmlm" ) );

        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap > redirects =
            registry.GetRedirectMap();
        CHECK( redirects.get() != NULL );
        if( redirects )
        {
            const MobileModLoader::Lua::RedirectResolution resolution =
                redirects->Resolve( "art\\both.bin" );
            CHECK( resolution.type ==
                   MobileModLoader::Lua::RedirectResolution::Handler );
            CHECK_EQ( resolution.modFileName,
                      std::string( "a_force.lmlm" ) );
            CHECK_EQ( resolution.target,
                      std::string( "Resources/force.lua" ) );
        }

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestModContentRegistry()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=A\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/a.p3d", "A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "A" } );
        CHECK( writer.Write( dir + "/a_mod.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=B\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/b.p3d", "B" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/shared.p3d", "B" } );
        CHECK( writer.Write( dir + "/b_mod.lmlm", files ) );
        CHECK( WriteFile( dir + "/bad.lmlm", "not an LSPA archive" ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK_EQ( static_cast< unsigned int >( manager.GetInvalidModCount() ), 1u );
        CHECK( manager.SetModEnabled( "a_mod.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b_mod.lmlm", false ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        std::string error;
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        std::shared_ptr< const MobileModLoader::VfsSnapshot > first =
            registry.GetSnapshot();
        CHECK( first.get() != NULL );
        CHECK_EQ( static_cast< unsigned int >( first->GetFileCount() ), 2u );
        CHECK_EQ( static_cast< unsigned int >( first->GetContents().size() ), 1u );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Unchanged );

        // A handle keeps the old snapshot and archive alive.
        MobileModLoader::VfsFileHandle handle;
        CHECK( MobileModLoader::VfsSnapshot::Open( first, "art/a.p3d", handle, error ) );

        CHECK( manager.SetModEnabled( "b_mod.lmlm", true ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        std::shared_ptr< const MobileModLoader::VfsSnapshot > second =
            registry.GetSnapshot();
        CHECK_EQ( static_cast< unsigned int >( second->GetFileCount() ), 3u );
        CHECK_EQ( static_cast< unsigned int >( second->GetConflictCount() ), 1u );
        CHECK( first->GetFileCount() == 2u ); // old snapshot still intact

        // Load order decides the conflict: the last enabled mod wins.
        CHECK( manager.SetLoadOrder( { "b_mod.lmlm", "a_mod.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        MobileModLoader::VfsFile winner;
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.p3d", winner ) );
        CHECK_EQ( winner.modFileName, "a_mod.lmlm" );

        CHECK( manager.SetLoadOrder( { "a_mod.lmlm", "b_mod.lmlm" } ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( registry.GetSnapshot()->Resolve( "art/shared.p3d", winner ) );
        CHECK_EQ( winner.modFileName, "b_mod.lmlm" );

        std::vector< unsigned char > data;
        CHECK( handle.Read( data, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ), "A" );

        CHECK( manager.SetModEnabled( "a_mod.lmlm", false ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK_EQ( static_cast< unsigned int >( registry.GetSnapshot()->GetFileCount() ), 2u );
        CHECK_EQ( static_cast< unsigned int >( registry.GetSnapshot()->GetContents().size() ), 1u );
        // The handle was opened before the unmount and still reads.
        CHECK( handle.Read( data, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ), "A" );

        // Concurrent reads on the same archive are serialized safely.
        std::atomic< int > failures( 0 );
        const MobileModLoader::VfsFileHandle sharedHandle = handle;
        const auto worker = [ &sharedHandle, &failures ]() {
            for( int i = 0; i < 50; ++i )
            {
                std::vector< unsigned char > buffer;
                std::string readError;
                if( !sharedHandle.Read( buffer, readError ) ||
                    std::string( buffer.begin(), buffer.end() ) != "A" )
                {
                    ++failures;
                }
            }
        };
        std::thread firstThread( worker );
        std::thread secondThread( worker );
        firstThread.join();
        secondThread.join();
        CHECK_EQ( failures.load(), 0 );

        // A failed build keeps the previous snapshot published.
        const std::shared_ptr< const MobileModLoader::VfsSnapshot > beforeFailure =
            registry.GetSnapshot();
        CHECK( WriteFile( dir + "/b_mod.lmlm", "corrupt archive" ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::BuildFailed );
        CHECK( registry.GetSnapshot().get() == beforeFailure.get() );
        CHECK( !registry.GetLastBuildError().empty() );

        RemoveTree( dir );
    }

    void TestSaveFailure()
    {
#if !defined( _WIN32 )
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string modsDir = dir + "/mods";
        const std::string readonlyDir = dir + "/readonly";
        CHECK( mkdir( modsDir.c_str(), 0700 ) == 0 );
        CHECK( mkdir( readonlyDir.c_str(), 0700 ) == 0 );

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=One\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/one.p3d", "1" } );
        CHECK( writer.Write( modsDir + "/one.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( modsDir );
        CHECK( manager.LoadModSettings( readonlyDir + "/ModLoader.ini" ) );
        CHECK( manager.Refresh() );
        CHECK( chmod( readonlyDir.c_str(), 0500 ) == 0 );

        CHECK( !manager.SetModEnabled( "one.lmlm", true ) );
        CHECK( !manager.IsModEnabled( "one.lmlm" ) );
        CHECK( !manager.GetMods()[ 0 ].enabled );

        CHECK( chmod( readonlyDir.c_str(), 0700 ) == 0 );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
#endif
    }

    // Characterization tests for stage 0: they freeze the current observable
    // behavior before the catalog/metadata stages touch it.
    void TestCharacterizationDependencySections()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=Dependency Sections\n"
            "RequiredHack=CustomFiles\n"
            "RequiredHack=\n"
            "OptionalHack=RestoreWaspDestroyDialog\n"
            "RequiredMod=MissingModOne\n"
            "ConflictingMod=OtherModOne\n"
            "[Other]\n"
            "RequiredHack=CustomText\n"
            "OptionalHack=MissingOptional\n"
            "requiredmod=MissingModTwo\n"
            "CONFLICTINGMOD=OtherModTwo\n"
            "[Setting]\n"
            "Name=Unrelated\n"
            "Type=TickBox\n"
            "RequiredHack=CustomLimits\n" } );
        CHECK( writer.Write( dir + "/sections.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
        manager.SetModsDirectory( dir );
        CHECK( manager.Refresh() );

        const MobileModLoader::ModInfo* info =
            FindModInfo( manager, "sections.lmlm" );
        CHECK( info != NULL );
        if( info != NULL )
        {
            // CollectValues() scans every section, not only [Miscellaneous].
            // Empty values are skipped; ordering follows the file per key.
            CHECK_EQ( info->capabilities.requiredHacks.size(),
                      static_cast< std::size_t >( 3 ) );
            CHECK_EQ( info->capabilities.optionalHacks.size(),
                      static_cast< std::size_t >( 2 ) );
            CHECK_EQ( info->capabilities.requiredMods.size(),
                      static_cast< std::size_t >( 2 ) );
            CHECK_EQ( info->capabilities.conflictingMods.size(),
                      static_cast< std::size_t >( 2 ) );
            if( info->capabilities.requiredHacks.size() == 3 )
            {
                CHECK_EQ( info->capabilities.requiredHacks[ 0 ], std::string( "CustomFiles" ) );
                CHECK_EQ( info->capabilities.requiredHacks[ 1 ], std::string( "CustomText" ) );
                CHECK_EQ( info->capabilities.requiredHacks[ 2 ], std::string( "CustomLimits" ) );
            }
            if( info->capabilities.optionalHacks.size() == 2 )
            {
                CHECK_EQ( info->capabilities.optionalHacks[ 0 ],
                          std::string( "RestoreWaspDestroyDialog" ) );
                CHECK_EQ( info->capabilities.optionalHacks[ 1 ], std::string( "MissingOptional" ) );
            }
            if( info->capabilities.requiredMods.size() == 2 )
            {
                CHECK_EQ( info->capabilities.requiredMods[ 0 ], std::string( "MissingModOne" ) );
                CHECK_EQ( info->capabilities.requiredMods[ 1 ], std::string( "MissingModTwo" ) );
            }
            if( info->capabilities.conflictingMods.size() == 2 )
            {
                CHECK_EQ( info->capabilities.conflictingMods[ 0 ], std::string( "OtherModOne" ) );
                CHECK_EQ( info->capabilities.conflictingMods[ 1 ], std::string( "OtherModTwo" ) );
            }
            CHECK( info->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Partial );
            CHECK( !info->capabilities.compatibilityReason.empty() );
        }

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestCharacterizationIgnoredLauncherKeys()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\n"
            "Title=Ignored Launcher Keys\n"
            "SupportedMod=SomeMod\n"
            "ConflictingHack=SomeHack\n"
            "RequiredFramework=FrameworkMod\n"
            "OptionalFramework=OptionalFrameworkMod\n"
            "RequiredLauncher=4.0.0\n"
            "UnsupportedLauncher=4.1.0\n"
            "Exclusive=true\n"
            "ForceOverride=true\n"
            "IgnoreConflicts=true\n"
            "Main=true\n"
            "Framework=false\n"
            "RequiredFile=some.file\n"
            "SupportedFile=other.file\n"
            "AllowedFile=another.file\n" } );
        CHECK( writer.Write( dir + "/ignored.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
        manager.SetModsDirectory( dir );
        CHECK( manager.Refresh() );

        const MobileModLoader::ModInfo* info =
            FindModInfo( manager, "ignored.lmlm" );
        CHECK( info != NULL );
        if( info != NULL )
        {
            // None of these launcher keys is interpreted by the current
            // capability model or by the current compatibility evaluation.
            CHECK( info->capabilities.requiredHacks.empty() );
            CHECK( info->capabilities.optionalHacks.empty() );
            CHECK( info->capabilities.requiredMods.empty() );
            CHECK( info->capabilities.conflictingMods.empty() );
            CHECK( info->capabilities.compatibility ==
                   MobileModLoader::ModCompatibility::Compatible );
            CHECK( info->capabilities.compatibilityReason.empty() );
            CHECK( !info->hasRewardScript );
        }

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestCharacterizationHackSettingsFile()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const std::string path = dir + "/ModLoader.ini";
        CHECK( WriteFile( path,
            "; characterization\n"
            "[Mods]\n"
            "Enabled=KeepMe.lmlm\n"
            "[Hacks]\n"
            "Enabled=NoJumpLimit\n"
            "Disabled=nojumplimit\n"
            "Disabled=NoTraffic\n"
            "Enabled=NoTraffic\n"
            "ENABLED=NoCoins\n"
            "[HackOptions]\n"
            "Option.NoJumpLimit.Limit=1\n"
            "Option.NoJumpLimit.Limit=2\n"
            "Option.NoTraffic.Key=first\n"
            "Option.NoCoins.Empty=\n" ) );

        MobileModLoader::ModSettings settings;
        CHECK( settings.Load( path ) );
        CHECK( settings.IsEnabled( "KeepMe.lmlm" ) );
        CHECK( settings.IsEnabled( "KEEPME.LMLM" ) );
        CHECK( !settings.IsHackEnabled( "NoJumpLimit", true ) );
        CHECK( settings.HasHackEnabled( "NoJumpLimit" ) );
        CHECK( settings.IsHackEnabled( "NoTraffic", false ) );
        CHECK( settings.IsHackEnabled( "NoCoins", false ) );
        CHECK( !settings.IsHackEnabled( "MissingHack", false ) );

        std::string option;
        CHECK( settings.GetHackOption( "NoJumpLimit", "Limit", option ) );
        CHECK_EQ( option, std::string( "2" ) );
        CHECK( settings.GetHackOption( "NoTraffic", "Key", option ) );
        CHECK_EQ( option, std::string( "first" ) );
        CHECK( settings.GetHackOption( "NoCoins", "Empty", option ) );
        CHECK( option.empty() );
        CHECK( !settings.GetHackOption( "NoJumpLimit", "Missing", option ) );

        CHECK( settings.Save() );
        MobileModLoader::ModSettings reloaded;
        CHECK( reloaded.Load( path ) );
        CHECK( reloaded.IsEnabled( "KeepMe.lmlm" ) );
        CHECK( !reloaded.IsHackEnabled( "NoJumpLimit", true ) );
        CHECK( reloaded.IsHackEnabled( "NoTraffic", false ) );
        CHECK( reloaded.IsHackEnabled( "NoCoins", false ) );
        CHECK( reloaded.GetHackOption( "NoJumpLimit", "Limit", option ) );
        CHECK_EQ( option, std::string( "2" ) );
        CHECK( reloaded.GetHackOption( "NoCoins", "Empty", option ) );
        CHECK( option.empty() );

        RemoveTree( dir );
    }

    // Optional local smoke test for real .lmlm files. It is skipped unless the
    // caller points MML_REAL_MODS_DIR at a directory of archives. It does not
    // enable mods and uses only a temporary ModLoader.ini path, so the external
    // directory and its settings are never modified.
    void TestRealModsSmoke()
    {
        const char* configured = std::getenv( "MML_REAL_MODS_DIR" );
        if( configured == NULL || configured[ 0 ] == '\0' )
        {
            std::printf( "Real mods smoke: skipped (MML_REAL_MODS_DIR not set)\n" );
            return;
        }

        const std::string modsDir( configured );
        const std::string tempDir = MakeTempDir();
        CHECK( !tempDir.empty() );
        if( tempDir.empty() )
        {
            return;
        }

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        CHECK( manager.LoadModSettings( tempDir + "/ModLoader.ini" ) );
        manager.SetModsDirectory( modsDir );
        const bool refreshed = manager.Refresh();
        CHECK( refreshed );
        if( refreshed )
        {
            const std::size_t scanned =
                manager.GetMods().size() + manager.GetInvalidMods().size();
            CHECK( scanned > 0 );
            std::size_t contentFailures = 0;
            for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
            {
                MobileModLoader::ModContent content;
                std::string error;
                if( !MobileModLoader::ModContentLoader::Load(
                        manager.GetMods()[ i ], content, error ) )
                {
                    ++contentFailures;
                    CHECK( error.empty() == false );
                }
            }
            CHECK_EQ( contentFailures, static_cast< std::size_t >( 0 ) );
            std::printf( "Real mods smoke: %u valid, %u invalid, %u content failures\n",
                         static_cast< unsigned int >( manager.GetMods().size() ),
                         static_cast< unsigned int >( manager.GetInvalidMods().size() ),
                         static_cast< unsigned int >( contentFailures ) );
        }

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( tempDir );
    }

    void TestLspaReadRange()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        std::string payload;
        for( int i = 0; i < 700; ++i )
        {
            payload.push_back( static_cast< char >( ( i * 7 + 3 ) & 0xFF ) );
        }

        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "CustomFiles/data.bin", payload } );
        files.push_back( ArchiveFile{ "CustomFiles/empty.bin", std::string() } );
        LspaWriter writer;
        CHECK( writer.Write( dir + "/ranges.lmlm", files ) );

        MobileModLoader::LspaArchive archive;
        std::string error;
        CHECK( archive.Open( dir + "/ranges.lmlm", error ) );
        const MobileModLoader::LspaArchive::Entry* entry =
            archive.FindFile( "customfiles/DATA.bin" );
        CHECK( entry != NULL );
        if( entry == NULL )
        {
            RemoveTree( dir );
            return;
        }

        std::vector< unsigned char > full;
        CHECK( archive.ReadFile( "CustomFiles/data.bin", full, 4096, error ) );
        CHECK_EQ( full.size(), payload.size() );

        const unsigned long long offsets[] = { 0, 1, 255, 511, 512, 513, 699 };
        for( std::size_t i = 0; i < sizeof( offsets ) / sizeof( offsets[ 0 ] ); ++i )
        {
            unsigned char byte = 0;
            CHECK( archive.ReadRange( *entry, offsets[ i ], &byte, 1, error ) );
            CHECK_EQ( static_cast< unsigned int >( byte ),
                      static_cast< unsigned int >(
                          full[ static_cast< std::size_t >( offsets[ i ] ) ] ) );
        }

        const struct { unsigned long long offset; std::size_t size; } chunks[] = {
            { 0, 700 }, { 0, 1 }, { 1, 511 }, { 512, 188 }, { 256, 256 }, { 699, 1 }
        };
        std::vector< unsigned char > buffer( 700 );
        for( std::size_t i = 0; i < sizeof( chunks ) / sizeof( chunks[ 0 ] ); ++i )
        {
            CHECK( archive.ReadRange( *entry, chunks[ i ].offset, &buffer[ 0 ],
                                      chunks[ i ].size, error ) );
            CHECK( std::memcmp( &buffer[ 0 ],
                                &full[ static_cast< std::size_t >( chunks[ i ].offset ) ],
                                chunks[ i ].size ) == 0 );
        }

        CHECK( !archive.ReadRange( *entry, 701, &buffer[ 0 ], 1, error ) );
        CHECK( !archive.ReadRange( *entry, 700, &buffer[ 0 ], 1, error ) );
        CHECK( !archive.ReadRange( *entry, 0, &buffer[ 0 ], 701, error ) );
        CHECK( !archive.ReadRange( *entry, 0, NULL, 1, error ) );
        CHECK( archive.ReadRange( *entry, 700, NULL, 0, error ) );

        const MobileModLoader::LspaArchive::Entry* empty =
            archive.FindFile( "CustomFiles/empty.bin" );
        CHECK( empty != NULL );
        if( empty != NULL )
        {
            CHECK( archive.ReadRange( *empty, 0, NULL, 0, error ) );
            CHECK( !archive.ReadRange( *empty, 0, &buffer[ 0 ], 1, error ) );
        }

        RemoveTree( dir );
    }

    void TestVfsRangeReads()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        std::string payload;
        for( int i = 0; i < 1000; ++i )
        {
            payload.push_back( static_cast< char >( ( i * 13 + 5 ) & 0xFF ) );
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Range\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/data.bin", payload } );
        files.push_back( ArchiveFile{ "CustomFiles/art/empty.bin", std::string() } );
        CHECK( writer.Write( dir + "/vfs.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/vfs.lmlm" ), content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );

        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MobileModLoader::VfsFileHandle handle;
        CHECK( MobileModLoader::VfsSnapshot::Open( snapshot, "ART\\Data.BIN",
                                                   handle, error ) );
        CHECK( handle.IsValid() );

        std::vector< unsigned char > full;
        CHECK( handle.Read( full, error ) );
        CHECK_EQ( full.size(), payload.size() );

        unsigned char buffer[ 300 ];
        const struct { unsigned long long offset; std::size_t size; } ranges[] = {
            { 0, 1 }, { 511, 1 }, { 512, 1 }, { 999, 1 }, { 0, 300 }, { 700, 300 }
        };
        for( std::size_t i = 0; i < sizeof( ranges ) / sizeof( ranges[ 0 ] ); ++i )
        {
            CHECK( handle.ReadRange( ranges[ i ].offset, buffer, ranges[ i ].size, error ) );
            CHECK( std::memcmp( buffer,
                                &full[ static_cast< std::size_t >( ranges[ i ].offset ) ],
                                ranges[ i ].size ) == 0 );
        }

        CHECK( !handle.ReadRange( 1001, buffer, 1, error ) );
        CHECK( !handle.ReadRange( 1000, buffer, 1, error ) );
        CHECK( !handle.ReadRange( 0, buffer, 1001, error ) );
        CHECK( !handle.ReadRange( 0, NULL, 1, error ) );
        CHECK( handle.ReadRange( 1000, NULL, 0, error ) );

        MobileModLoader::VfsFileHandle emptyHandle;
        CHECK( MobileModLoader::VfsSnapshot::Open( snapshot, "art/empty.bin",
                                                   emptyHandle, error ) );
        CHECK( emptyHandle.ReadRange( 0, NULL, 0, error ) );
        CHECK( !emptyHandle.ReadRange( 0, buffer, 1, error ) );

        MobileModLoader::VfsFileHandle invalidHandle;
        CHECK( !invalidHandle.ReadRange( 0, buffer, 1, error ) );

        // Concurrent partial reads on the same .lmlm.
        std::atomic< int > mismatches( 0 );
        const unsigned char* expected =
            reinterpret_cast< const unsigned char* >( payload.data() );
        std::thread readerA( [ &handle, &mismatches, expected ]() {
            unsigned char local[ 500 ];
            std::string readError;
            for( int i = 0; i < 200; ++i )
            {
                if( !handle.ReadRange( 0, local, sizeof( local ), readError ) ||
                    std::memcmp( local, expected, sizeof( local ) ) != 0 )
                {
                    ++mismatches;
                }
            }
        } );
        std::thread readerB( [ &handle, &mismatches, expected ]() {
            unsigned char local[ 500 ];
            std::string readError;
            for( int i = 0; i < 200; ++i )
            {
                if( !handle.ReadRange( 500, local, sizeof( local ), readError ) ||
                    std::memcmp( local, expected + 500, sizeof( local ) ) != 0 )
                {
                    ++mismatches;
                }
            }
        } );
        readerA.join();
        readerB.join();
        CHECK_EQ( mismatches.load(), 0 );

        // A newly published snapshot does not invalidate an open handle.
        MobileModLoader::VirtualFileSystem emptyVfs;
        std::vector< MobileModLoader::ModContent > emptyContents;
        std::shared_ptr< MobileModLoader::VfsSnapshot > second(
            new MobileModLoader::VfsSnapshot() );
        CHECK( second->Build( emptyVfs, emptyContents, error ) );
        CHECK( handle.ReadRange( 0, buffer, 16, error ) );

        RemoveTree( dir );
    }

    void TestRadSource()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        std::string payload;
        for( int i = 0; i < 1000; ++i )
        {
            payload.push_back( static_cast< char >( ( i * 11 + 1 ) & 0xFF ) );
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Source\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/data.bin", payload } );
        CHECK( writer.Write( dir + "/source.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/source.lmlm" ), content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MML_RadSource* source = NULL;
        unsigned int size = 0;
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "art/data.bin", &source, &size, error ),
                  MobileModLoader::RadSourceCreated );
        CHECK( source != NULL );
        CHECK_EQ( size, static_cast< unsigned int >( payload.size() ) );

        if( source != NULL )
        {
            std::vector< unsigned char > buffer( payload.size() );
            CHECK( MML_RadSourceRead( source, 0, &buffer[ 0 ],
                                      static_cast< unsigned int >( buffer.size() ) ) );
            CHECK( std::memcmp( &buffer[ 0 ], payload.data(), payload.size() ) == 0 );

            // Reads past EOF are zero-filled: RAD rounds to the sector size.
            unsigned char tail[ 64 ];
            std::memset( tail, 0xAA, sizeof( tail ) );
            CHECK( MML_RadSourceRead( source, 990, tail, sizeof( tail ) ) );
            CHECK( std::memcmp( tail, payload.data() + 990, 10 ) == 0 );
            for( std::size_t i = 10; i < sizeof( tail ); ++i )
            {
                CHECK_EQ( static_cast< unsigned int >( tail[ i ] ), 0u );
            }

            unsigned char beyond[ 16 ];
            std::memset( beyond, 0xAA, sizeof( beyond ) );
            CHECK( MML_RadSourceRead( source, 1000, beyond, sizeof( beyond ) ) );
            for( std::size_t i = 0; i < sizeof( beyond ); ++i )
            {
                CHECK_EQ( static_cast< unsigned int >( beyond[ i ] ), 0u );
            }

            CHECK( MML_RadSourceRead( source, 0, NULL, 0 ) );
            CHECK( !MML_RadSourceRead( source, 0, NULL, 1 ) );
            MML_RadSourceRelease( source );
        }

        source = NULL;
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "art/missing.bin", &source, &size, error ),
                  MobileModLoader::RadSourceNotHandled );
        CHECK( source == NULL );
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      std::shared_ptr< const MobileModLoader::VfsSnapshot >(),
                      "art/data.bin", &source, &size, error ),
                  MobileModLoader::RadSourceNotHandled );
        CHECK_EQ( MML_RadSourceCreate( "definitely/not/a/mod/file.bin", "/",
                                       &source, &size, NULL, 0 ), 0 );
        CHECK( !MML_RadSourceRead( NULL, 0, &size, 1 ) );

        RemoveTree( dir );
    }

    void TestRadRedirectsAndHandlers()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        // Mod A: exact redirects, handlers (including FCM-style Level and
        // language handlers) and resources.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Mod A\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/plain.bin", "PLAIN" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/orig.bin", "ORIG_A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/redir.bin", "RED_A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/chain1.bin", "CH1" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/chain2.bin", "CH2" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/baseonly.bin", "BASEONLY" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/invalid.bin", "INVALID" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/prio.bin", "PRIO_A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/L3_TERRA.p3d", "TERRA3" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/L7_TERRA.p3d", "TERRA7" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/cars/ambul.p3d", "CAR_ORIG" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/cars/ambul_a.p3d", "CAR_A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/lang.bin", "LANG_E" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/error.bin", "ERR" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/loop.bin", "LOOP" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/misshandler.bin", "MISS" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/no_re_h.bin", "NORE" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/reenter.bin", "REENTER" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/emit.bin", "EMIT_ORIG" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/both.p3d", "BOTH_A" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/noscript.bin", "NOSCRIPT" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/basehandler.bin", "BASEH" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/samescript.bin", "SAME" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/poison.bin", "POISON_ORIG" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/checkstate.bin", "STATE_ORIG" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/long.bin", "LONG_ORIG" } );
        files.push_back( ArchiveFile{ "Resources/BaseTarget.lua",
            "Redirect(\"/GameData/art/base_from_handler.bin\")\n" } );
        files.push_back( ArchiveFile{ "Resources/SamePath.lua",
            "Redirect(GetPath())\n" } );
        files.push_back( ArchiveFile{ "Resources/SetLevel.lua",
            "local Path = GetPath()\n"
            "Level = tonumber(Path:match(\"L(%d)_TERRA\"))\n" } );
        files.push_back( ArchiveFile{ "Resources/HandleCars.lua",
            "if Level == 3 then\n"
            "  local Path = GetPath()\n"
            "  local NewPath = Path:gsub(\"%.p3d$\", \"_a.p3d\")\n"
            "  Redirect(\"/GameData/\" .. NewPath)\n"
            "end\n" } );
        files.push_back( ArchiveFile{ "Resources/LangRedirect.lua",
            "if GetGameLanguage() == \"F\" then\n"
            "  Redirect(GetModPath() .. \"/Resources/lang/fr.bin\")\n"
            "end\n" } );
        files.push_back( ArchiveFile{ "Resources/Loop.lua", "while true do end\n" } );
        files.push_back( ArchiveFile{ "Resources/Error.lua", "error(\"boom\")\n" } );
        files.push_back( ArchiveFile{ "Resources/MissingTarget.lua",
            "Redirect(\"/Mods/a.lmlm/Resources/missing.bin\")\n" } );
        files.push_back( ArchiveFile{ "Resources/NoRedirect.lua", "local x = 1\n" } );
        files.push_back( ArchiveFile{ "Resources/Reentrant.lua", "Output(\"reenter\")\n" } );
        files.push_back( ArchiveFile{ "Resources/Emit.lua",
            "Output(\"gen-\")\nOutput(\"content\")\n" } );
        files.push_back( ArchiveFile{ "Resources/Binary.lua",
            "Output( string.char( 0x50, 0x33, 0x44, 0xFF, 0x0C, 0, 0, 0 ) )\n"
            "Output( string.char( 0x05, 0, 0, 0, 0x41, 0, 0x42 ) )\n" } );
        files.push_back( ArchiveFile{ "Resources/Poison.lua",
            "Poisoned = true\nerror(\"poison\")\n" } );
        files.push_back( ArchiveFile{ "Resources/CheckState.lua",
            "if Poisoned ~= nil then error(\"poisoned state\") end\n"
            "Output(\"CLEAN\")\n" } );
        files.push_back( ArchiveFile{ "Resources/Long.lua",
            "local total = 0\n"
            "for i = 1, 2000000 do total = total + i end\n"
            "if total <= 0 then error(\"overflow\") end\n"
            "Output(\"long-done\")\n" } );
        files.push_back( ArchiveFile{ "Resources/lang/fr.bin", "FR" } );
        files.push_back( ArchiveFile{ "Resources/HELPER2.bin", "DOFILE_TARGET" } );
        files.push_back( ArchiveFile{ "Resources/lib/helper.lua",
            "HelperValue = \"HELPER\"\n" } );
        files.push_back( ArchiveFile{ "Resources/lib/helper2.lua",
            "Loaded2 = \"2\"\n" } );
        files.push_back( ArchiveFile{ "Resources/UseDofile.lua",
            "dofile( Paths.Lib .. \"helper.lua\" )\n"
            "local chunk = assert( loadfile( Paths.Lib .. \"helper2.lua\" ) )\n"
            "chunk()\n"
            "Redirect( GetModPath() .. \"/Resources/\" .. HelperValue .. Loaded2 .. \".bin\" )\n" } );
        // Init script, run once per mod state like the launcher's LuaSupport.
        files.push_back( ArchiveFile{ "CustomFiles.lua",
            "Paths = { Lib = GetModPath() .. \"/Resources/lib/\" }\n"
            "assert( type( GetTime() ) == \"number\" )\n"
            "assert( IsTesting() == false )\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathRedirections]\n"
            "art\\\\orig.bin=art\\\\redir.bin\n"
            "art\\\\chain1.bin=art\\\\chain2.bin\n"
            "art\\\\chain2.bin=art\\\\chain1.bin\n"
            "art\\\\baseonly.bin=art\\\\nothere.bin\n"
            "art\\\\invalid.bin=..\\\\evil.bin\n"
            "art\\\\prio.bin=art\\\\redir.bin\n"
            "[PathHandlers]\n"
            "art\\\\L?_TERRA.p3d=Resources/SetLevel.lua\n"
            "art\\\\cars\\\\*.p3d=Resources/HandleCars.lua\n"
            "art\\\\lang.bin=Resources/LangRedirect.lua\n"
            "art\\\\loop.bin=Resources/Loop.lua\n"
            "art\\\\error.bin=Resources/Error.lua\n"
            "art\\\\missinghandler.bin=Resources/MissingTarget.lua\n"
            "art\\\\misshandler.bin=Resources/MissingTarget.lua\n"
            "art\\\\no_re_h.bin=Resources/NoRedirect.lua\n"
            "art\\\\reenter.bin=Resources/Reentrant.lua\n"
            "art\\\\both.p3d=Resources/HandleCars.lua\n"
            "art\\\\basehandler.bin=Resources/BaseTarget.lua\n"
            "art\\\\samescript.bin=Resources/SamePath.lua\n"
            "art\\\\emit.bin=Resources/Emit.lua\n"
            "art\\\\binary.bin=Resources/Binary.lua\n"
            "art\\\\poison.bin=Resources/Poison.lua\n"
            "art\\\\checkstate.bin=Resources/CheckState.lua\n"
            "art\\\\long.bin=Resources/Long.lua\n"
            "art\\\\dofile.bin=Resources/UseDofile.lua\n"
            "art\\\\noscript.bin=Resources/NotThere.lua\n" } );
        CHECK( writer.Write( dir + "/a.lmlm", files ) );

        // Mod B: higher priority (loaded later). Wins for prio.bin and the
        // wildcard handler on both.p3d.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Mod B\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/prio.bin", "PRIO_B" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/priority.bin", "P_B" } );
        files.push_back( ArchiveFile{ "Resources/override.bin", "B_OVERRIDE" } );
        files.push_back( ArchiveFile{ "Resources/HandleOverride.lua",
            "Redirect(GetModPath() .. \"/Resources/override.bin\")\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.ini",
            "[PathRedirections]\n"
            "art\\\\prio.bin=art\\\\priority.bin\n"
            "[PathHandlers]\n"
            "art\\\\both.p3d=Resources/HandleOverride.lua\n" } );
        CHECK( writer.Write( dir + "/b.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        const std::shared_ptr< const MobileModLoader::VfsSnapshot > snapshot =
            registry.GetSnapshot();
        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap > redirects =
            registry.GetRedirectMap();
        CHECK( snapshot.get() != NULL );
        CHECK( redirects.get() != NULL );

        class TestDiagnostics : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            TestDiagnostics() : outputs( 0 ), alerts( 0 ), pauses( 0 ) {}
            std::function< void( const std::string& ) > onOutput;
            int outputs;
            int alerts;
            int pauses;
            void Output( const std::string& message )
            {
                ++outputs;
                if( onOutput )
                {
                    onOutput( message );
                }
            }
            void Alert( const std::string& ) { ++alerts; }
            void Pause() { ++pauses; }
        };

        TestDiagnostics diagnostics;
        MobileModLoader::Lua::PathHandlerHost host( &diagnostics, 50000ULL );
        CHECK_EQ( MobileModLoader::GetGameLanguage(), std::string( "E" ) );
        MobileModLoader::SetGameLanguage( "Z" ); // unknown: ignored
        CHECK_EQ( MobileModLoader::GetGameLanguage(), std::string( "E" ) );
        MobileModLoader::SetGameLanguage( "F" );
        CHECK_EQ( MobileModLoader::GetGameLanguage(), std::string( "F" ) );

        std::string lastRewrite;
        std::function< int( const std::string&, std::string& ) > openBytes;
        openBytes = [ & ]( const std::string& path, std::string& bytes ) -> int
        {
            bytes.clear();
            lastRewrite.clear();
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            std::string error;
            const MobileModLoader::RadSourceStatus status =
                MobileModLoader::CreateRadSourceWithMods(
                    snapshot, redirects, &host, path, &source, &size, error,
                    &lastRewrite );
            if( status == MobileModLoader::RadSourceCreated && source != NULL )
            {
                if( size > 0 )
                {
                    std::vector< unsigned char > buffer( size );
                    CHECK( MML_RadSourceRead( source, 0, &buffer[ 0 ], size ) );
                    bytes.assign( buffer.begin(), buffer.end() );
                }
                MML_RadSourceRelease( source );
            }
            return static_cast< int >( status );
        };

        std::string bytes;
        CHECK_EQ( openBytes( "art\\plain.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "PLAIN" ) );
        CHECK( lastRewrite.empty() );

        // Exact redirect to a mod-provided target.
        CHECK_EQ( openBytes( "art\\orig.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "RED_A" ) );

        // Redirect cycle falls back to the original file.
        CHECK_EQ( openBytes( "art\\chain1.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "CH1" ) );

        // Redirect to a base-game file (not in the VFS): RAD is asked to open
        // the target path instead.
        CHECK_EQ( openBytes( "art\\baseonly.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceNotHandled ) );
        CHECK_EQ( lastRewrite, std::string( "art\\nothere.bin" ) );

        // Handler redirect to a base-game path: same rewrite contract.
        CHECK_EQ( openBytes( "art\\basehandler.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceNotHandled ) );
        CHECK_EQ( lastRewrite, std::string( "art\\base_from_handler.bin" ) );

        // VFS dofile/loadfile plus the init-script bootstrap: the handler
        // sees Paths and the functions defined by the dofile'd libraries.
        CHECK_EQ( openBytes( "art\\dofile.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "DOFILE_TARGET" ) );

        // Output() in a path handler is the replacement file content (the
        // launcher contract used by FCM's Game.* command emitters).
        CHECK_EQ( openBytes( "art\\emit.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "gen-content" ) );

        // Binary Output() must preserve embedded NUL bytes across multiple
        // calls (SHAR Latino's P3D diff handler emits a binary P3D this way).
        std::string expectedBinary;
        expectedBinary += 'P';
        expectedBinary += '3';
        expectedBinary += 'D';
        expectedBinary += static_cast< char >( 0xFF );
        expectedBinary += static_cast< char >( 0x0C );
        expectedBinary += std::string( 3, '\0' );
        expectedBinary += static_cast< char >( 0x05 );
        expectedBinary += std::string( 3, '\0' );
        expectedBinary += 'A';
        expectedBinary += static_cast< char >( 0 );
        expectedBinary += 'B';
        CHECK_EQ( openBytes( "art\\binary.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, expectedBinary );

        // Handler redirecting to the same path: no rewrite, original served.
        CHECK_EQ( openBytes( "art\\samescript.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "SAME" ) );
        CHECK( lastRewrite.empty() );

        // Invalid redirect destination is skipped; original is used.
        CHECK_EQ( openBytes( "art\\invalid.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "INVALID" ) );

        // Priority: B loaded after A wins on equal priority.
        CHECK_EQ( openBytes( "art\\prio.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "P_B" ) );

        // Priority for wildcard handlers too.
        CHECK_EQ( openBytes( "art\\both.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "B_OVERRIDE" ) );

        // Handler script missing: original.
        CHECK_EQ( openBytes( "art\\noscript.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "NOSCRIPT" ) );

        // Handler runtime error: original.
        CHECK_EQ( openBytes( "art\\error.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "ERR" ) );

        // A failed handler drops its Lua state so half-open launcher globals
        // (Game.lua scopes, LastPath, mod globals) cannot poison later files.
        CHECK_EQ( openBytes( "art\\poison.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "POISON_ORIG" ) );
        CHECK_EQ( openBytes( "art\\checkstate.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "CLEAN" ) );

        // Production instruction budget covers large P3D/map handlers
        // (FTSIY's HandleP3D legitimately exceeds the old 1M limit).
        CHECK( MobileModLoader::kRadHandlerInstructionLimit >= 10000000ULL );
        {
            MobileModLoader::Lua::PathHandlerHost productionHost(
                &diagnostics, MobileModLoader::kRadHandlerInstructionLimit );
            MML_RadSource* longSource = NULL;
            unsigned int longSize = 0;
            std::string longError;
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &productionHost, "art\\long.bin",
                          &longSource, &longSize, longError ),
                      MobileModLoader::RadSourceCreated );
            CHECK( longSource != NULL );
            if( longSource != NULL )
            {
                std::vector< unsigned char > data( longSize );
                CHECK( longSize > 0 &&
                       MML_RadSourceRead( longSource, 0, &data[ 0 ],
                                          longSize ) );
                CHECK_EQ( std::string( data.begin(), data.end() ),
                          std::string( "long-done" ) );
                MML_RadSourceRelease( longSource );
            }
        }

        // Runaway handler hits the instruction limit quickly: original.
        CHECK_EQ( openBytes( "art\\loop.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "LOOP" ) );

        // Handler redirects to a missing target: original.
        CHECK_EQ( openBytes( "art\\misshandler.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "MISS" ) );

        // Handler without Redirect(): original.
        CHECK_EQ( openBytes( "art\\no_re_h.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "NORE" ) );

        // GetGameLanguage() sees the language set by the engine.
        CHECK_EQ( openBytes( "art\\lang.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "FR" ) );
        MobileModLoader::SetGameLanguage( "E" );
        CHECK_EQ( openBytes( "art\\lang.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "LANG_E" ) );

        // Level global persists across handler invocations (shared per-mod state).
        CHECK_EQ( openBytes( "art\\L3_TERRA.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "TERRA3" ) );
        CHECK_EQ( openBytes( "art\\cars\\ambul.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "CAR_A" ) );
        CHECK_EQ( openBytes( "art\\L7_TERRA.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( openBytes( "art\\cars\\ambul.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "CAR_ORIG" ) );
        // Requested path case differs from the archive entry (FCM stores
        // L3_TERRA.p3d uppercase while the engine asks for l3_TERRA.p3d).
        // GetPath() must expose the canonical archive spelling so
        // case-sensitive Lua patterns (SetLevel.lua) keep working.
        CHECK_EQ( openBytes( "art\\l3_TERRA.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "TERRA3" ) );
        CHECK_EQ( openBytes( "art\\cars\\ambul.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "CAR_A" ) );

        // /Mods namespace targets open directly, independent of the merged VFS.
        CHECK_EQ( openBytes( "/Mods/a.lmlm/Resources/lang/fr.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "FR" ) );
        CHECK_EQ( openBytes( "art\\not_a_mod.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceNotHandled ) );

        // Reentrancy guard: a handler callback that opens a file on the same
        // thread must not run Lua recursively or deadlock.
        int nestedStatus = -1;
        diagnostics.onOutput = [ & ]( const std::string& )
        {
            std::string nestedBytes;
            nestedStatus = openBytes( "art\\reenter.bin", nestedBytes );
        };
        CHECK_EQ( openBytes( "art\\reenter.bin", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        CHECK_EQ( bytes, std::string( "reenter" ) );
        CHECK_EQ( nestedStatus, static_cast< int >( MobileModLoader::RadSourceCreated ) );
        diagnostics.onOutput = std::function< void( const std::string& ) >();

        // Concurrency: one Lua state per mod serialized by the host.
        CHECK_EQ( openBytes( "art\\L3_TERRA.p3d", bytes ),
                  static_cast< int >( MobileModLoader::RadSourceCreated ) );
        std::atomic< int > failures( 0 );
        std::vector< std::thread > threads;
        for( int t = 0; t < 4; ++t )
        {
            threads.push_back( std::thread( [ & ]()
            {
                for( int i = 0; i < 25; ++i )
                {
                    MML_RadSource* source = NULL;
                    unsigned int size = 0;
                    std::string error;
                    const MobileModLoader::RadSourceStatus status =
                        MobileModLoader::CreateRadSourceWithMods(
                            snapshot, redirects, &host, "art\\cars\\ambul.p3d",
                            &source, &size, error );
                    if( status != MobileModLoader::RadSourceCreated || source == NULL )
                    {
                        ++failures;
                        continue;
                    }
                    std::vector< unsigned char > data( size );
                    if( size != 5 ||
                        !MML_RadSourceRead( source, 0, &data[ 0 ], size ) ||
                        std::string( data.begin(), data.end() ) != "CAR_A" )
                    {
                        ++failures;
                    }
                    MML_RadSourceRelease( source );
                }
            } ) );
        }
        for( std::size_t i = 0; i < threads.size(); ++i )
        {
            threads[ i ].join();
        }
        CHECK_EQ( failures.load(), 0 );
        CHECK( diagnostics.outputs >= 1 );

        // Disabling a mod removes its redirects/handlers from the published
        // map: prio.bin now resolves through A.
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap > onlyA =
            registry.GetRedirectMap();
        CHECK( onlyA.get() != NULL );
        MobileModLoader::Lua::RedirectResolution resolution =
            onlyA->Resolve( "art\\prio.bin" );
        CHECK( resolution.type == MobileModLoader::Lua::RedirectResolution::Redirect );
        CHECK_EQ( resolution.target, std::string( "art\\\\redir.bin" ) );

        MobileModLoader::SetGameLanguage( "E" );
        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestPathHandlerConfigurationRefresh()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Configured Handler\n"
            "[Setting]\nName=Value\nType=MultipleChoice\n"
            "Option=Off\nOption=On\nDefault=0\n" } );
        files.push_back( ArchiveFile{ "CustomFiles.lua",
            "ConfigValue = GetSetting(\"Value\")\n" } );
        files.push_back( ArchiveFile{ "Resources/handler.lua",
            "Output(string.format(\"%d\", ConfigValue))\n" } );
        CHECK( writer.Write( dir + "/cfg.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/cfg.lmlm" ), content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        class RefreshDiagnostics
            : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            RefreshDiagnostics() : last() {}
            void Output( const std::string& message ) { last = message; }
            void Alert( const std::string& ) {}
            void Pause() {}
            std::string last;
        };

        MobileModLoader::ModConfiguration& configuration =
            MobileModLoader::ModConfiguration::GetInstance();
        const std::string previousPath = configuration.GetPath();
        CHECK( configuration.Load( dir + "/ModSettings.ini" ) );
        CHECK( configuration.SetValue( "cfg.lmlm", "Value", "1" ) );

        RefreshDiagnostics diagnostics;
        MobileModLoader::Lua::PathHandlerHost host( &diagnostics, 1000000ULL );
        const auto run = [ & ]( std::string& output ) -> bool
        {
            std::string redirected;
            std::string handlerError;
            output.clear();
            const bool ok = host.Run( snapshot, "cfg.lmlm",
                                      "Resources/handler.lua",
                                      "art\\test.bin", redirected,
                                      handlerError, &output, NULL );
            if( !ok )
            {
                std::printf( "Config handler failed: %s\n",
                             handlerError.c_str() );
            }
            return ok;
        };

        std::string output;
        CHECK( run( output ) );
        CHECK_EQ( output, std::string( "1" ) );

        // Changing a per-mod setting invalidates the cached Lua state so the
        // init script (CustomFiles.lua) sees the new value on the next call.
        CHECK( configuration.SetValue( "cfg.lmlm", "Value", "0" ) );
        CHECK( run( output ) );
        CHECK_EQ( output, std::string( "0" ) );

        if( !previousPath.empty() )
        {
            CHECK( configuration.Load( previousPath ) );
        }
        else
        {
            configuration.Load( std::string() );
        }
        RemoveTree( dir );
    }

    void TestRadRealFcmHandlers()
    {
        const char* archive = std::getenv( "MML_FCM_ARCHIVE" );
        if( archive == NULL || archive[ 0 ] == '\0' )
        {
            return;
        }

        const std::string archivePath( archive );
        const std::string archiveName =
            MobileModLoader::PathUtils::FileName( archivePath );
        std::string archiveDir = archivePath;
        if( archiveDir.size() > archiveName.size() )
        {
            archiveDir.erase( archiveDir.size() - archiveName.size() );
            if( !archiveDir.empty() && archiveDir[ archiveDir.size() - 1 ] == '/' )
            {
                archiveDir.erase( archiveDir.size() - 1 );
            }
        }

        // Make the mod visible to MmlLuaModContext so GetModPath() returns
        // /Mods/FCM Full Game Plus.lmlm, as the real launcher does.
        const std::string settingsDir = MakeTempDir();
        CHECK( !settingsDir.empty() );
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( archiveDir );
        manager.LoadModSettings( settingsDir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( archivePath ), content, error ) );
        CHECK( !content.pathHandlers.empty() );
        CHECK( !content.pathRedirects.empty() );

        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        std::shared_ptr< MobileModLoader::Lua::ModRedirectMap > redirects(
            new MobileModLoader::Lua::ModRedirectMap() );
        MobileModLoader::Lua::ModRedirectConfig config;
        config.modFileName = content.modFileName;
        config.priority = 0;
        for( std::size_t i = 0; i < content.pathRedirects.size(); ++i )
        {
            config.redirects.push_back(
                std::make_pair( content.pathRedirects[ i ].gamePath,
                                content.pathRedirects[ i ].targetPath ) );
        }
        for( std::size_t i = 0; i < content.pathHandlers.size(); ++i )
        {
            config.handlers.push_back(
                std::make_pair( content.pathHandlers[ i ].gamePath,
                                content.pathHandlers[ i ].luaScript ) );
        }
        redirects->Add( config );

        class FcmDiagnostics : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            FcmDiagnostics() : outputs( 0 ), alerts( 0 ), pauses( 0 ) {}
            int outputs;
            int alerts;
            int pauses;
            void Output( const std::string& ) { ++outputs; }
            void Alert( const std::string& ) { ++alerts; }
            void Pause() { ++pauses; }
        };
        FcmDiagnostics diagnostics;
        MobileModLoader::Lua::PathHandlerHost host( &diagnostics );

        // Synthetic original game files: the six FCM handlers that failed
        // before only needed ReadFile/Exists to resolve base game content.
        class SyntheticBaseFiles
            : public MobileModLoader::BaseGameFileSystem
        {
        public:
            SyntheticBaseFiles() : reads( 0 ) {}

            bool Exists( const std::string& path, bool& isDirectory )
            {
                isDirectory = false;
                return Matches( path );
            }

            bool ReadFile( const std::string& path, std::string& contents )
            {
                contents.clear();
                if( !Matches( path ) )
                {
                    return false;
                }
                ++reads;
                const std::string lower =
                    MobileModLoader::PathUtils::ToLowerAscii( path );
                if( MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                        lower, ".spt" ) )
                {
                    contents =
                        "create daSoundResourceData named fixture_sound\n"
                        "{\n"
                        "}\n";
                }
                else if( MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                             lower, ".p3d" ) )
                {
                    // Minimal valid little-endian P3D with no chunks:
                    // identifier 0xFF443350, header length 12, length 12.
                    contents.assign( 12, '\0' );
                    contents[ 0 ] = 0x50;
                    contents[ 1 ] = 0x33;
                    contents[ 2 ] = 0x44;
                    contents[ 3 ] = static_cast< char >( 0xFF );
                    contents[ 4 ] = 12;
                    contents[ 8 ] = 12;
                }
                else
                {
                    // .rsd: HandleKetchup substrings from byte 2049.
                    contents.assign( 4096, 'R' );
                }
                return true;
            }

            int reads;

        private:
            static bool Matches( const std::string& path )
            {
                return MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                           path, ".spt" ) ||
                       MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                           path, ".rsd" ) ||
                       MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                           path, ".p3d" );
            }
        };

        // Real HandleCustomDialog.lua + GetGameLanguage(): every language
        // folder resolves through GetModPath() to an entry inside the archive.
        const char* const languages[ 4 ] = { "E", "F", "G", "S" };
        for( int i = 0; i < 4; ++i )
        {
            MobileModLoader::SetGameLanguage( languages[ i ] );
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &host,
                          "sanjay\\w_idlereply_san_1.rsd",
                          &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL );
            CHECK( size > 0 );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }
        CHECK_EQ( diagnostics.alerts, 0 );

        // Real SetLevel.lua (level terra) then real BustedSound.lua, which
        // reads the persistent Level global and redirects to a mod resource
        // when Level == 7. Confirms both the shared state and real Redirect().
        MobileModLoader::SetGameLanguage( "E" );
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            MobileModLoader::CreateRadSourceWithMods(
                snapshot, redirects, &host, "art\\L7_TERRA.p3d",
                &source, &size, error );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }
        unsigned long long expectedSize = 0;
        CHECK( snapshot->FindModEntry( content.modFileName,
                                       "Resources/sound/busted_halloween.rsd",
                                       expectedSize ) );
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &host,
                          "sound\\soundfx\\gameplay\\busted_03.rsd",
                          &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL );
            CHECK_EQ( size, static_cast< unsigned int >( expectedSize ) );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        // A real handler that needs an API outside this stage's scope
        // (HandleTextBible.lua uses P3D) must fail cleanly and fall back.
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            MobileModLoader::CreateRadSourceWithMods(
                snapshot, redirects, &host,
                "art\\frontend\\scrooby\\resource\\txtbible\\srr2.p3d",
                &source, &size, error );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        // A real exact redirect to an original game file: RAD is asked to
        // open the target path instead (the file is not inside the mod).
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            std::string rewritten;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &host,
                          "conversations\\c_clever_1_noboxconv_hom_l7m5.rsd",
                          &source, &size, error, &rewritten ),
                      MobileModLoader::RadSourceNotHandled );
            CHECK( source == NULL );
            CHECK_EQ( rewritten,
                      std::string( "conversations\\c_clever_1_convinit_hom_l7m5.rsd" ) );
        }

        // A real wildcard handler (HandleLevels.lua): after Level is set to 3,
        // opening l3z1.p3d is redirected to the mod's own l3y1.p3d.
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            MobileModLoader::CreateRadSourceWithMods(
                snapshot, redirects, &host, "art\\L3_TERRA.p3d",
                &source, &size, error );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }
        unsigned long long levelFileSize = 0;
        CHECK( snapshot->FindModEntry( content.modFileName,
                                       "CustomFiles/art/l3y1.p3d",
                                       levelFileSize ) );
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            std::string rewritten;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &host, "art\\l3z1.p3d",
                          &source, &size, error, &rewritten ),
                      MobileModLoader::RadSourceCreated );
            CHECK( rewritten.empty() );
            CHECK_EQ( size, static_cast< unsigned int >( levelFileSize ) );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        // Per-mod settings: Meta.ini defaults plus a stored value, isolated
        // in the ModConfiguration file.
        MobileModLoader::ModConfiguration configuration;
        CHECK( configuration.Load( settingsDir + "/ModSettings.ini" ) );
        MobileModLoader::Lua::MmlLuaModContext settingsContext(
            content.modFileName, std::string(), &configuration );
        std::string setting;
        CHECK( settingsContext.GetSetting( "Style", setting ) );
        CHECK_EQ( setting, std::string( "0" ) );
        CHECK( settingsContext.GetSetting( "SwapAB", setting ) );
        CHECK_EQ( setting, std::string( "false" ) );
        CHECK( settingsContext.GetSetting( "UnsupportedCheck", setting ) );
        CHECK_EQ( setting, std::string( "true" ) );
        CHECK( settingsContext.GetSetting( "ValidateGameLua", setting ) );
        CHECK_EQ( setting, std::string( "false" ) );
        CHECK( configuration.SetValue( content.modFileName, "Style", "2" ) );
        CHECK( settingsContext.GetSetting( "Style", setting ) );
        CHECK_EQ( setting, std::string( "2" ) );
        // GetSettings keeps the Meta.ini spelling scripts rely on.
        std::vector< std::pair< std::string, std::string > > allSettings;
        settingsContext.GetSettings( allSettings );
        bool hasOriginalCase = false;
        for( std::size_t i = 0; i < allSettings.size(); ++i )
        {
            hasOriginalCase = hasOriginalCase ||
                              ( allSettings[ i ].first == "ValidateGameLua" &&
                                allSettings[ i ].second == "false" );
        }
        CHECK( hasOriginalCase );

        // Compatibility probe: run every declared handler once with a path
        // derived from its pattern and report how many complete. Handlers
        // that need game-side APIs (Game.*) still fail; the exact numbers are
        // documented in the report.
        int handlersOk = 0;
        int handlersFailed = 0;
        std::map< std::string, int > failureReasons;
        for( std::size_t i = 0; i < content.pathHandlers.size(); ++i )
        {
            const MobileModLoader::ModPathHandler& handler =
                content.pathHandlers[ i ];
            std::string path = handler.gamePath;
            for( std::size_t c = 0; c < path.size(); ++c )
            {
                if( path[ c ] == '?' )
                {
                    path[ c ] = '1';
                }
                else if( path[ c ] == '*' )
                {
                    path[ c ] = 'x';
                }
            }
            std::string redirected;
            std::string handlerError;
            if( host.Run( snapshot, content.modFileName, handler.luaScript,
                          path, redirected, handlerError ) )
            {
                ++handlersOk;
            }
            else
            {
                ++handlersFailed;
                const std::size_t line = handlerError.find( '\n' );
                ++failureReasons[ handler.luaScript + " | " +
                                  handlerError.substr( 0, line ) ];
            }
        }
        CHECK( handlersOk >= 100 ); // regression floor for the real FCM
        CHECK_EQ( handlersFailed, 6 );
        std::printf( "FCM handlers: %d ok, %d failed of %u\n", handlersOk,
                     handlersFailed,
                     static_cast< unsigned int >( content.pathHandlers.size() ) );
        for( std::map< std::string, int >::const_iterator it =
                 failureReasons.begin(); it != failureReasons.end(); ++it )
        {
            std::printf( "  %dx %s\n", it->second, it->first.c_str() );
        }

        // With the synthetic base files available the same probe must pass
        // every handler, including the four HandleDialog entries,
        // HandleKetchup and HandleTextBible.
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > baseFiles(
            new SyntheticBaseFiles() );
        SyntheticBaseFiles* synthetic =
            static_cast< SyntheticBaseFiles* >( baseFiles.get() );
        MobileModLoader::Lua::PathHandlerHost baseHost(
            &diagnostics, 1000000ULL, baseFiles );
        int withBaseOk = 0;
        int withBaseFailed = 0;
        std::map< std::string, int > withBaseFailureReasons;
        for( std::size_t i = 0; i < content.pathHandlers.size(); ++i )
        {
            const MobileModLoader::ModPathHandler& handler =
                content.pathHandlers[ i ];
            std::string path = handler.gamePath;
            for( std::size_t c = 0; c < path.size(); ++c )
            {
                if( path[ c ] == '?' )
                {
                    path[ c ] = '1';
                }
                else if( path[ c ] == '*' )
                {
                    path[ c ] = 'x';
                }
            }
            std::string redirected;
            std::string handlerError;
            if( baseHost.Run( snapshot, content.modFileName,
                              handler.luaScript, path, redirected,
                              handlerError ) )
            {
                ++withBaseOk;
            }
            else
            {
                ++withBaseFailed;
                const std::size_t line = handlerError.find( '\n' );
                ++withBaseFailureReasons[ handler.luaScript + " | " +
                                          handlerError.substr( 0, line ) ];
            }
        }
        std::printf( "FCM handlers with base fixtures: %d ok, %d failed of %u\n",
                     withBaseOk, withBaseFailed,
                     static_cast< unsigned int >( content.pathHandlers.size() ) );
        for( std::map< std::string, int >::const_iterator it =
                 withBaseFailureReasons.begin();
             it != withBaseFailureReasons.end(); ++it )
        {
            std::printf( "  %dx %s\n", it->second, it->first.c_str() );
        }
        CHECK_EQ( withBaseFailed, 0 );
        CHECK_EQ( static_cast< std::size_t >( withBaseOk ),
                  content.pathHandlers.size() );
        CHECK( synthetic->reads > 0 );

        // FCM CustomFiles.lua now finishes (LensFlare built-in enabled) and
        // loads Game.lua/SaveGame.lua. Its *.mfk / *.con handlers execute
        // the matching Lua script and emit console script text with Output().
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &baseHost,
                          "scripts\\missions\\level01\\m0sdl.mfk",
                          &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL );
            if( source != NULL && size > 0 )
            {
                std::vector< unsigned char > data( size );
                CHECK( MML_RadSourceRead( source, 0, &data[ 0 ], size ) );
                const std::string generated( data.begin(), data.end() );
                CHECK( generated.find( "LoadP3DFile" ) != std::string::npos );
                CHECK( generated.find( "mission0cam.p3d" ) != std::string::npos );
            }
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          snapshot, redirects, &baseHost,
                          "scripts\\cars\\rocke_v.con",
                          &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL );
            if( source != NULL && size > 0 )
            {
                std::vector< unsigned char > data( size );
                CHECK( MML_RadSourceRead( source, 0, &data[ 0 ], size ) );
                const std::string generated( data.begin(), data.end() );
                CHECK( generated.find( "SetMass" ) != std::string::npos );
                CHECK( generated.find( "SetDriver" ) != std::string::npos );
            }
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        MobileModLoader::SetGameLanguage( "E" );
        manager.SetModsDirectory( std::string() );
        if( !settingsDir.empty() )
        {
            RemoveTree( settingsDir );
        }
    }

    void TestRadRealLongNightHandlers()
    {
        const char* archive = std::getenv( "MML_LONGNIGHT_ARCHIVE" );
        if( archive == NULL || archive[ 0 ] == '\0' )
        {
            return;
        }

        const std::string archivePath( archive );
        const std::string archiveName =
            MobileModLoader::PathUtils::FileName( archivePath );
        std::string archiveDir = archivePath;
        if( archiveDir.size() > archiveName.size() )
        {
            archiveDir.erase( archiveDir.size() - archiveName.size() );
            if( !archiveDir.empty() &&
                archiveDir[ archiveDir.size() - 1 ] == '/' )
            {
                archiveDir.erase( archiveDir.size() - 1 );
            }
        }

        const std::string settingsDir = MakeTempDir();
        CHECK( !settingsDir.empty() );
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( archiveDir );
        manager.LoadModSettings( settingsDir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        const MobileModLoader::ModInfo* info = NULL;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            if( MobileModLoader::PathUtils::ToLowerAscii(
                    manager.GetMods()[ i ].fileName ) ==
                MobileModLoader::PathUtils::ToLowerAscii( archiveName ) )
            {
                info = &manager.GetMods()[ i ];
                break;
            }
        }
        CHECK( info != NULL );
        if( info == NULL )
        {
            manager.SetModsDirectory( std::string() );
            RemoveTree( settingsDir );
            return;
        }
        CHECK( manager.SetModEnabled( info->fileName, true ) );
        CHECK_EQ( info->metadata.internalName,
                  std::string( "alonglongnight" ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            *info, content, error ) );
        CHECK( !content.pathHandlers.empty() );

        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MobileModLoader::Lua::MmlLuaModContext context( content.modFileName );
        CHECK_EQ( context.GetMainMod(), std::string( "alonglongnight" ) );

        class LongNightDiagnostics
            : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            LongNightDiagnostics() : outputs( 0 ), alerts( 0 ), pauses( 0 ) {}
            int outputs;
            int alerts;
            int pauses;
            void Output( const std::string& ) { ++outputs; }
            void Alert( const std::string& ) { ++alerts; }
            void Pause() { ++pauses; }
        };
        LongNightDiagnostics diagnostics;
        MobileModLoader::Lua::PathHandlerHost host(
            &diagnostics, MobileModLoader::kRadHandlerInstructionLimit );

        const auto runHandler = [ & ]( const std::string& script,
                                       const std::string& path,
                                       std::string& output ) -> bool
        {
            std::string redirected;
            std::string handlerError;
            output.clear();
            const bool ok = host.Run( snapshot, content.modFileName, script,
                                      path, redirected, handlerError,
                                      &output, NULL );
            if( !ok )
            {
                std::printf( "Long Night handler failed: %s -> %s\n",
                             script.c_str(), handlerError.c_str() );
            }
            else if( !redirected.empty() )
            {
                std::printf( "Long Night handler redirected: %s -> %s\n",
                             script.c_str(), redirected.c_str() );
            }
            return ok;
        };

        // First call also runs CustomFiles.lua (GetMainMod/GetFileName are
        // required by its HUD bootstrap and car handler).
        std::string output;
        CHECK( runHandler( "Resources/scripts/missions/level01/leveli.lua",
                           "scripts\\missions\\level01\\leveli.mfk",
                           output ) );
        CHECK( output.find( "EnableTutorialMode" ) != std::string::npos );
        CHECK( output.find( "InitLevelPlayerVehicle" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/handlers/MissionInit.lua",
                           "scripts\\missions\\level01\\m0i.mfk", output ) );
        CHECK( output.find( "SelectMission" ) != std::string::npos );
        CHECK( output.find( "\"m0\"" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/cars/HandleCON.lua",
                           "scripts\\cars\\kwik_v.con", output ) );
        CHECK( output.find( "SetMass" ) != std::string::npos );
        CHECK( output.find( "SetDriver" ) != std::string::npos );
        CHECK( output.find( "apu" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/cars/HandleCON.lua",
                           "scripts\\cars\\Missions\\level01\\M1dest.con",
                           output ) );
        CHECK( output.find( "SetMass" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/hud/hudtype.lua",
                           "art\\frontend\\scrooby\\ingame.p3d",
                           output ) );
        CHECK( output.size() > 1000 );
        CHECK( output.compare( 0, 4, "P3D\xFF" ) == 0 );

        CHECK_EQ( diagnostics.alerts, 0 );
        MobileModLoader::SetGameLanguage( "E" );
        manager.SetModsDirectory( std::string() );
        RemoveTree( settingsDir );
    }

    void TestRadRealFtsiyHandlers()
    {
        const char* archive = std::getenv( "MML_FTSIY_ARCHIVE" );
        if( archive == NULL || archive[ 0 ] == '\0' )
        {
            return;
        }

        const std::string archivePath( archive );
        const std::string archiveName =
            MobileModLoader::PathUtils::FileName( archivePath );
        std::string archiveDir = archivePath;
        if( archiveDir.size() > archiveName.size() )
        {
            archiveDir.erase( archiveDir.size() - archiveName.size() );
            if( !archiveDir.empty() &&
                archiveDir[ archiveDir.size() - 1 ] == '/' )
            {
                archiveDir.erase( archiveDir.size() - 1 );
            }
        }

        const std::string settingsDir = MakeTempDir();
        CHECK( !settingsDir.empty() );
        if( settingsDir.empty() )
        {
            return;
        }
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( archiveDir );
        manager.LoadModSettings( settingsDir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        const MobileModLoader::ModInfo* info = NULL;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            if( MobileModLoader::PathUtils::ToLowerAscii(
                    manager.GetMods()[ i ].fileName ) ==
                MobileModLoader::PathUtils::ToLowerAscii( archiveName ) )
            {
                info = &manager.GetMods()[ i ];
                break;
            }
        }
        CHECK( info != NULL );
        if( info == NULL )
        {
            manager.SetModsDirectory( std::string() );
            RemoveTree( settingsDir );
            return;
        }
        CHECK( manager.SetModEnabled( info->fileName, true ) );
        CHECK_EQ( info->metadata.internalName, std::string( "FTSIY" ) );

        // Every RequiredHack must resolve to a known entry (Partial,
        // Supported or NotApplicable); none may stay Unsupported.
        const MobileModLoader::HackResolution resolution =
            MobileModLoader::HackRegistry::GetInstance().Resolve(
                info->capabilities.requiredHacks );
        std::size_t unsupported = 0;
        bool hasRewardQuest = false;
        bool hasAnimationSet = false;
        bool hasWalkerCam = false;
        for( std::size_t i = 0; i < resolution.requirements.size(); ++i )
        {
            const MobileModLoader::HackRequirement& requirement =
                resolution.requirements[ i ];
            if( requirement.status ==
                MobileModLoader::CapabilityStatus::Unsupported )
            {
                ++unsupported;
                std::printf( "FTSIY unsupported hack: %s\n",
                             requirement.id.c_str() );
            }
            hasRewardQuest = hasRewardQuest ||
                requirement.id == "customrewardquestsupport";
            hasAnimationSet = hasAnimationSet ||
                requirement.id == "customanimationsetsupport";
            hasWalkerCam = hasWalkerCam ||
                requirement.id == "walkercameradatasupport";
        }
        CHECK_EQ( unsupported, static_cast< std::size_t >( 0 ) );
        CHECK( hasRewardQuest );
        CHECK( hasAnimationSet );
        CHECK( hasWalkerCam );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            *info, content, error ) );
        CHECK( !content.pathHandlers.empty() );

        // Publish the same content through ModContentRegistry so the
        // loader hack-file APIs used by the engine hacks see FTSIY's root
        // INI files and the runtime uses the real snapshot/redirect map.
        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        const MobileModLoader::RefreshResult refreshed =
            registry.RefreshIfNeeded( manager );
        CHECK( refreshed == MobileModLoader::RefreshResult::Published ||
               refreshed == MobileModLoader::RefreshResult::Unchanged );
        const std::shared_ptr< const MobileModLoader::VfsSnapshot >
            publishedSnapshot = registry.GetSnapshot();
        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap >
            publishedRedirects = registry.GetRedirectMap();
        CHECK( publishedSnapshot.get() != NULL );
        CHECK( publishedRedirects.get() != NULL );

        class FtsiyDiagnostics
            : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            FtsiyDiagnostics() : outputs( 0 ), alerts( 0 ), pauses( 0 ) {}
            int outputs;
            int alerts;
            int pauses;
            void Output( const std::string& ) { ++outputs; }
            void Alert( const std::string& ) { ++alerts; }
            void Pause() { ++pauses; }
        };

        class FtsiyBaseFiles
            : public MobileModLoader::BaseGameFileSystem
        {
        public:
            FtsiyBaseFiles() : reads( 0 ) {}

            bool Exists( const std::string& path, bool& isDirectory )
            {
                isDirectory = false;
                return Matches( path );
            }

            bool ReadFile( const std::string& path, std::string& contents )
            {
                contents.clear();
                if( !Matches( path ) )
                {
                    return false;
                }
                ++reads;
                contents =
                    "create daCONFile fixture;\n"
                    "SetTopSpeedKmh(180.0);\n"
                    "SetGasScale(10.0);\n"
                    "SetHitPoints(10.0);\n"
                    "SetSlipGasScale(8.0);\n"
                    "SetBrakeScale(12.5);\n"
                    "SetMaxWheelTurnAngle(50.0);\n"
                    "SetHighSpeedSteeringDrop(4.0);\n"
                    "SetTireGrip(60.0);\n"
                    "SetNormalSteering(110.0);\n"
                    "SetSlipSteering(80.0);\n"
                    "SetMass(1500.0);\n"
                    "SetSuspensionLimit(0.6);\n"
                    "SetSpringK(0.4);\n"
                    "SetDamperC(0.3);\n"
                    "SetSuspensionYOffset(0.0);\n"
                    "SetWheelieRange(1.0);\n"
                    "SetDonutTorque(1.0);\n"
                    "SetMaxSpeedBurstTime(4.0);\n";
                return true;
            }

            int reads;

        private:
            static bool Matches( const std::string& path )
            {
                const std::string lower =
                    MobileModLoader::PathUtils::ToLowerAscii( path );
                return MobileModLoader::PathUtils::StartsWithCaseInsensitive(
                           lower, "scripts/cars/" ) &&
                       MobileModLoader::PathUtils::EndsWithCaseInsensitive(
                           lower, ".con" );
            }
        };

        // Root config files required by the new hacks are visible through
        // the loader hack-file API (including FTSIY's singular
        // IncreasedRewardsLimit.ini spelling).
        {
            std::vector< MobileModLoader::ModHackEntry > entries;
            CHECK( MobileModLoader::GetHackEntries(
                "CustomRewardQuestSupport.ini", entries ) );
            CHECK( !entries.empty() );
            bool hasWasps = false;
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                if( entries[ i ].section == "ShowQuestComplete" &&
                    entries[ i ].key == "Wasps" )
                {
                    hasWasps = true;
                }
            }
            CHECK( hasWasps );
            entries.clear();
            CHECK( MobileModLoader::GetHackEntries(
                "IncreasedRewardsLimit.ini", entries ) );
            CHECK( !entries.empty() );
        }

        // Named GetSettings lookup: FTSIY scripts call
        // GetSettings(GetModName()) and GetSettings("FrameLimiter").
        MobileModLoader::Lua::MmlLuaModContext context( content.modFileName );
        std::vector< std::pair< std::string, std::string > > values;
        context.GetSettings( "FrameLimiter", values );
        bool hasFrameRate = false;
        for( std::size_t i = 0; i < values.size(); ++i )
        {
            if( values[ i ].first == "TargetFrameRate" &&
                values[ i ].second == "60" )
            {
                hasFrameRate = true;
            }
        }
        CHECK( hasFrameRate );

        FtsiyDiagnostics diagnostics;
        std::shared_ptr< MobileModLoader::BaseGameFileSystem > baseFiles(
            new FtsiyBaseFiles() );
        MobileModLoader::Lua::PathHandlerHost host(
            &diagnostics, MobileModLoader::kRadHandlerInstructionLimit,
            baseFiles );

        const auto runHandler = [ & ]( const std::string& script,
                                       const std::string& path,
                                       std::string& output ) -> bool
        {
            std::string redirected;
            std::string handlerError;
            output.clear();
            const bool ok = host.Run( publishedSnapshot, content.modFileName, script,
                                      path, redirected, handlerError,
                                      &output, NULL );
            if( !ok )
            {
                std::printf( "FTSIY handler failed: %s -> %s\n",
                             script.c_str(), handlerError.c_str() );
            }
            return ok;
        };

        std::string output;
        // First call initializes CustomFiles.lua (settings.lua, P3D2, Game).
        CHECK( runHandler( "Resources/scripts/handlers/HandleLevelLoad.lua",
                           "art/frontend/dynaload/images/loading/loading1.p3d",
                           output ) );
        CHECK( runHandler( "Resources/scripts/missions/level01/leveli.lua",
                           "scripts\\missions\\level01\\leveli.mfk", output ) );
        CHECK( output.find( "EnableTutorialMode" ) != std::string::npos );
        CHECK( output.find( "InitLevelPlayerVehicle" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/missions/level01/level.lua",
                           "scripts\\missions\\level01\\level.mfk", output ) );
        CHECK( output.find( "AddMission" ) != std::string::npos );
        CHECK( output.find( "\"m8\"" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/missions/rewards.lua",
                           "scripts\\missions\\rewards.mfk", output ) );
        CHECK( output.find( "BindReward" ) != std::string::npos );
        CHECK( output.find( "\"wasps\"" ) != std::string::npos );
        CHECK( output.find( "\"busted\"" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/handlers/HandleP3D.lua",
                           "art\\l1_TERRA.p3d", output ) );
        CHECK( output.size() > 1000 );
        CHECK( output.compare( 0, 4, "P3D\xFF" ) == 0 );

        CHECK( runHandler( "Resources/scripts/handlers/HandleChar.lua",
                           "art\\chars\\fatton_m.p3d", output ) );
        CHECK( output.size() > 1000 );
        CHECK( output.compare( 0, 4, "P3D\xFF" ) == 0 );

        CHECK( runHandler( "Resources/scripts/handlers/HandleCon.lua",
                           "scripts\\cars\\apu_v.con", output ) );
        CHECK( output.find( "SetGamblingOdds" ) != std::string::npos );

        // Route the same New Game requests through RadSource with the real
        // published FTSIY redirect/handler map: generated .mfk scripts and
        // modified P3D files must be produced instead of falling back to
        // missing files.
        const char* const generatedPaths[] = {
            "scripts\\missions\\level01\\leveli.mfk",
            "scripts\\missions\\level01\\level.mfk",
            "scripts\\missions\\rewards.mfk",
            "art\\frontend\\dynaload\\images\\loading\\loading1.p3d",
            "art\\l1_TERRA.p3d",
            "art\\chars\\fatton_m.p3d"
        };
        for( std::size_t i = 0;
             i < sizeof( generatedPaths ) / sizeof( generatedPaths[ 0 ] );
             ++i )
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          publishedSnapshot, publishedRedirects, &host, generatedPaths[ i ],
                          &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL && size > 0 );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        CHECK_EQ( diagnostics.alerts, 0 );
        MobileModLoader::SetGameLanguage( "E" );
        manager.SetModsDirectory( std::string() );
        RemoveTree( settingsDir );
    }

    void TestRadRealFharHandlers()
    {
        const char* archive = std::getenv( "MML_FHAR_ARCHIVE" );
        if( archive == NULL || archive[ 0 ] == '\0' )
        {
            return;
        }

        const std::string archivePath( archive );
        const std::string archiveName =
            MobileModLoader::PathUtils::FileName( archivePath );
        std::string archiveDir = archivePath;
        if( archiveDir.size() > archiveName.size() )
        {
            archiveDir.erase( archiveDir.size() - archiveName.size() );
            if( !archiveDir.empty() &&
                archiveDir[ archiveDir.size() - 1 ] == '/' )
            {
                archiveDir.erase( archiveDir.size() - 1 );
            }
        }

        const std::string settingsDir = MakeTempDir();
        CHECK( !settingsDir.empty() );
        if( settingsDir.empty() )
        {
            return;
        }
        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( archiveDir );
        manager.LoadModSettings( settingsDir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        const MobileModLoader::ModInfo* info = NULL;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            if( MobileModLoader::PathUtils::ToLowerAscii(
                    manager.GetMods()[ i ].fileName ) ==
                MobileModLoader::PathUtils::ToLowerAscii( archiveName ) )
            {
                info = &manager.GetMods()[ i ];
                break;
            }
        }
        CHECK( info != NULL );
        if( info == NULL )
        {
            manager.SetModsDirectory( std::string() );
            RemoveTree( settingsDir );
            return;
        }
        CHECK( manager.SetModEnabled( info->fileName, true ) );
        CHECK_EQ( info->metadata.internalName, std::string( "FL1D" ) );

        // Every RequiredHack (and the RequiredMod=HoverCarRefraction
        // fallback chain) must resolve to a known entry, never Unsupported.
        const MobileModLoader::HackResolution resolution =
            MobileModLoader::HackRegistry::GetInstance().Resolve(
                info->capabilities.requiredHacks );
        std::size_t unsupported = 0;
        for( std::size_t i = 0; i < resolution.requirements.size(); ++i )
        {
            const MobileModLoader::HackRequirement& requirement =
                resolution.requirements[ i ];
            if( requirement.status ==
                MobileModLoader::CapabilityStatus::Unsupported )
            {
                ++unsupported;
                std::printf( "FHAR unsupported hack: %s\n",
                             requirement.id.c_str() );
            }
        }
        CHECK_EQ( unsupported, static_cast< std::size_t >( 0 ) );
        const MobileModLoader::HackResolution hover =
            MobileModLoader::HackRegistry::GetInstance().Resolve(
                std::vector< std::string >( 1, "HoverCarRefraction" ) );
        CHECK_EQ( hover.requirements.size(), static_cast< std::size_t >( 3 ) );
        for( std::size_t i = 0; i < hover.requirements.size(); ++i )
        {
            CHECK( hover.requirements[ i ].status !=
                   MobileModLoader::CapabilityStatus::Unsupported );
        }
        const MobileModLoader::HackRegistry::Entry* hoverEntry =
            MobileModLoader::HackRegistry::GetInstance().Find(
                ModHackIds::HoverCarRefraction );
        CHECK( hoverEntry != NULL );
        if( hoverEntry != NULL )
        {
            CHECK( hoverEntry->builtin );
            CHECK( hoverEntry->enabledByDefault );
            CHECK( hoverEntry->status ==
                   MobileModLoader::CapabilityStatus::Partial );
        }
        const char* const fharHacks[] = {
            ModHackIds::NoMainMenuCameraAnimations,
            ModHackIds::HUDMapIgnorePlayerHeight,
            ModHackIds::CustomVertexShaderSupport,
            ModHackIds::RefractionShaderSupport,
            ModHackIds::CustomAnimationSetSupport,
            ModHackIds::CustomShopSupport,
            ModHackIds::CustomSkinPreviewAnimations,
            ModHackIds::PhoneBoothPreviewSupport3D,
            ModHackIds::IncreasedVideoResolutionSupport
        };
        for( std::size_t i = 0;
             i < sizeof( fharHacks ) / sizeof( fharHacks[ 0 ] ); ++i )
        {
            const MobileModLoader::HackRegistry::Entry* entry =
                MobileModLoader::HackRegistry::GetInstance().Find(
                    fharHacks[ i ] );
            CHECK( entry != NULL );
            if( entry != NULL )
            {
                CHECK( entry->status !=
                       MobileModLoader::CapabilityStatus::Unsupported );
            }
        }

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            *info, content, error ) );
        CHECK( !content.pathHandlers.empty() );

        // Publish through ModContentRegistry so hack-file APIs and the real
        // redirect/handler map are exercised.
        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        const MobileModLoader::RefreshResult refreshed =
            registry.RefreshIfNeeded( manager );
        CHECK( refreshed == MobileModLoader::RefreshResult::Published ||
               refreshed == MobileModLoader::RefreshResult::Unchanged );
        const std::shared_ptr< const MobileModLoader::VfsSnapshot >
            publishedSnapshot = registry.GetSnapshot();
        const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap >
            publishedRedirects = registry.GetRedirectMap();
        CHECK( publishedSnapshot.get() != NULL );
        CHECK( publishedRedirects.get() != NULL );
        if( !publishedSnapshot || !publishedRedirects )
        {
            manager.SetModsDirectory( std::string() );
            RemoveTree( settingsDir );
            return;
        }

        {
            std::vector< MobileModLoader::ModHackEntry > entries;
            CHECK( MobileModLoader::GetHackEntries(
                "CustomLimits.ini", entries ) );
            CHECK( !entries.empty() );
            bool hasMultiController = false;
            bool hasArrowLimits = false;
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string section =
                    MobileModLoader::PathUtils::ToLowerAscii(
                        entries[ i ].section );
                const std::string key =
                    MobileModLoader::PathUtils::ToLowerAscii(
                        entries[ i ].key );
                if( section == "animentities" &&
                    key == "multicontrollerlimit" )
                {
                    hasMultiController = true;
                }
                if( section == "animentities" &&
                    ( key == "darrowanimlimit" ||
                      key == "warrowanimlimit" ) )
                {
                    hasArrowLimits = true;
                }
            }
            CHECK( hasMultiController );
            CHECK( hasArrowLimits );
        }

        class FharDiagnostics
            : public MobileModLoader::Lua::LuaDiagnostics
        {
        public:
            FharDiagnostics() : outputs( 0 ), alerts( 0 ), pauses( 0 ) {}
            int outputs;
            int alerts;
            int pauses;
            void Output( const std::string& ) { ++outputs; }
            void Alert( const std::string& ) { ++alerts; }
            void Pause() { ++pauses; }
        };

        FharDiagnostics diagnostics;
        MobileModLoader::Lua::PathHandlerHost host(
            &diagnostics, MobileModLoader::kRadHandlerInstructionLimit );

        const auto runHandler = [ & ]( const std::string& script,
                                       const std::string& path,
                                       std::string& output,
                                       std::string* redirectedOut ) -> bool
        {
            std::string redirected;
            std::string handlerError;
            output.clear();
            const bool ok = host.Run( publishedSnapshot, content.modFileName,
                                      script, path, redirected, handlerError,
                                      &output, NULL );
            if( !ok )
            {
                std::printf( "FHAR handler failed: %s -> %s\n",
                             script.c_str(), handlerError.c_str() );
            }
            if( redirectedOut != NULL )
            {
                *redirectedOut = redirected;
            }
            return ok;
        };

        std::string output;
        // First call initializes CustomFiles.lua (settings, Game.lua,
        // MissionManager, Hooks, sound helpers, etc.).
        CHECK( runHandler( "Resources/scripts/missions/level01/leveli.lua",
                           "scripts\\missions\\level01\\leveli.mfk",
                           output, NULL ) );
        CHECK( output.find( "EnableTutorialMode" ) != std::string::npos );
        CHECK( output.find( "InitLevelPlayerVehicle" ) != std::string::npos );
        CHECK( output.find( "AddCharacter" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/missions/level01/level.lua",
                           "scripts\\missions\\level01\\level.mfk",
                           output, NULL ) );
        CHECK( output.find( "AddMission" ) != std::string::npos );
        CHECK( output.find( "LoadP3DFile" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/missions/rewards.lua",
                           "scripts\\missions\\rewards.mfk",
                           output, NULL ) );
        CHECK( output.find( "BindReward" ) != std::string::npos );

        // Sunday-drive load initializes MissionAttempts before MissionLoad.
        CHECK( runHandler( "Resources/scripts/handlers/SDLoad.lua",
                           "scripts\\missions\\level01\\m0sdl.mfk",
                           output, NULL ) );
        CHECK( output.find( "LoadP3DFile" ) != std::string::npos );
        CHECK( output.find( "m0.p3d" ) != std::string::npos );
        CHECK( runHandler( "Resources/scripts/handlers/SDInit.lua",
                           "scripts\\missions\\level01\\m0sdi.mfk",
                           output, NULL ) );
        CHECK( output.find( "SetDynaLoadData" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/handlers/MissionInit.lua",
                           "scripts\\missions\\level01\\m0i.mfk",
                           output, NULL ) );
        CHECK( output.find( "SelectMission" ) != std::string::npos );
        CHECK( runHandler( "Resources/scripts/handlers/MissionLoad.lua",
                           "scripts\\missions\\level01\\m0l.mfk",
                           output, NULL ) );
        CHECK( output.find( "LoadDisposableCar" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/missions/level01/m1i.lua",
                           "scripts\\missions\\level01\\m1i.mfk",
                           output, NULL ) );
        CHECK( output.find( "SelectMission" ) != std::string::npos );
        CHECK( runHandler( "Resources/scripts/missions/level01/sr1l.lua",
                           "scripts\\missions\\level01\\sr1l.mfk",
                           output, NULL ) );
        CHECK( output.find( "LoadP3DFile" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/handlers/HandleDialog.lua",
                           "sound\\scripts\\dialog.spt", output, NULL ) );
        CHECK( output.find( "daSoundResourceData" ) != std::string::npos );

        CHECK( runHandler( "Resources/scripts/handlers/HandlePhoneboothCar.lua",
                           "art\\frontend\\dynaload\\cars\\fry_v.p3d",
                           output, NULL ) );
        CHECK( output.size() > 1000 );

        std::string redirected;
        CHECK( runHandler( "Resources/scripts/handlers/mainmenu/menuscene.lua",
                           "art\\frontend\\scrooby\\resource\\pure3d\\camset.p3d",
                           output, &redirected ) );
        CHECK( redirected.find( "/Resources/art/custommenu/" ) !=
               std::string::npos );
        CHECK( runHandler( "Resources/scripts/handlers/UIOptions/UIOptions.lua",
                           "art\\frontend\\scrooby\\ingame.p3d",
                           output, &redirected ) );
        CHECK( redirected.find( "/Resources/art/ui/ingame1.p3d" ) !=
               std::string::npos );

        // RadSource with the real FHAR map: generated mission scripts and
        // the redirected frontend files must resolve without file-not-found.
        const char* const generatedPaths[] = {
            "scripts\\missions\\level01\\leveli.mfk",
            "scripts\\missions\\level01\\level.mfk",
            "scripts\\missions\\rewards.mfk",
            "scripts\\missions\\level01\\m0sdl.mfk",
            "art\\frontend\\scrooby\\resource\\pure3d\\camset.p3d",
            "art\\frontend\\scrooby\\ingame.p3d"
        };
        for( std::size_t i = 0;
             i < sizeof( generatedPaths ) / sizeof( generatedPaths[ 0 ] );
             ++i )
        {
            MML_RadSource* source = NULL;
            unsigned int size = 0;
            error.clear();
            CHECK_EQ( MobileModLoader::CreateRadSourceWithMods(
                          publishedSnapshot, publishedRedirects, &host,
                          generatedPaths[ i ], &source, &size, error ),
                      MobileModLoader::RadSourceCreated );
            CHECK( source != NULL && size > 0 );
            if( source != NULL )
            {
                MML_RadSourceRelease( source );
            }
        }

        CHECK_EQ( diagnostics.alerts, 0 );
        MobileModLoader::SetGameLanguage( "E" );
        manager.SetModsDirectory( std::string() );
        RemoveTree( settingsDir );
    }

    void TestRadSourceSizeLimit()
    {
#if !defined( _WIN32 )
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "CustomFiles/art/huge.bin", "x" } );
        const std::string path = dir + "/huge.lmlm";
        CHECK( writer.Write( path, files ) );

        // One 64-bit entry: size field at 2050, offset at 2058, data at 2560.
        const unsigned char hugeSize[ 8 ] = { 0x01, 0x00, 0x00, 0x00,
                                              0x01, 0x00, 0x00, 0x00 };
        CHECK( PatchAt( path, 2050, hugeSize, 8 ) );
        const unsigned long long huge = 0x100000001ull; // 4 GiB + 1
        CHECK( truncate( path.c_str(),
                         static_cast< off_t >( 2560 + huge ) ) == 0 );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load( MakeModInfo( path ),
                                                        content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MML_RadSource* source = NULL;
        unsigned int size = 0;
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "art/huge.bin", &source, &size, error ),
                  MobileModLoader::RadSourceFailed );
        CHECK( source == NULL );
        CHECK( !error.empty() );

        RemoveTree( dir );
#endif
    }

    void TestRadSourceLifetime()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        std::string payloadA;
        std::string payloadB;
        for( int i = 0; i < 600; ++i )
        {
            payloadA.push_back( static_cast< char >( ( i * 3 + 7 ) & 0xFF ) );
        }
        for( int i = 0; i < 500; ++i )
        {
            payloadB.push_back( static_cast< char >( ( i * 5 + 2 ) & 0xFF ) );
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Lifetime\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/a.bin", payloadA } );
        files.push_back( ArchiveFile{ "CustomFiles/art/b.bin", payloadB } );
        CHECK( writer.Write( dir + "/lifetime.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/lifetime.lmlm" ), content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MML_RadSource* sourceA = NULL;
        MML_RadSource* sourceB = NULL;
        unsigned int sizeA = 0;
        unsigned int sizeB = 0;
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "art/a.bin", &sourceA, &sizeA, error ),
                  MobileModLoader::RadSourceCreated );
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "art/b.bin", &sourceB, &sizeB, error ),
                  MobileModLoader::RadSourceCreated );

        MobileModLoader::VfsFileHandle handleA;
        CHECK( MobileModLoader::VfsSnapshot::Open( snapshot, "art/a.bin",
                                                   handleA, error ) );

        std::vector< unsigned char > readA( sizeA );
        std::vector< unsigned char > readB( sizeB );
        CHECK( MML_RadSourceRead( sourceA, 0, &readA[ 0 ], sizeA ) );
        CHECK( MML_RadSourceRead( sourceB, 0, &readB[ 0 ], sizeB ) );

        // Releasing one source must not invalidate the other source nor an
        // already open handle: all of them share the snapshot/ArchiveReader.
        MML_RadSourceRelease( sourceA );
        sourceA = NULL;

        std::memset( &readB[ 0 ], 0, readB.size() );
        CHECK( MML_RadSourceRead( sourceB, 0, &readB[ 0 ], sizeB ) );
        CHECK( std::memcmp( &readB[ 0 ], payloadB.data(), payloadB.size() ) == 0 );

        unsigned char buffer[ 32 ];
        CHECK( handleA.ReadRange( 0, buffer, sizeof( buffer ), error ) );
        CHECK( std::memcmp( buffer, payloadA.data(), sizeof( buffer ) ) == 0 );

        MML_RadSourceRelease( sourceB );
        sourceB = NULL;

        // The handle keeps snapshot and archive alive after both sources die.
        CHECK( handleA.ReadRange( 100, buffer, sizeof( buffer ), error ) );
        CHECK( std::memcmp( buffer, payloadA.data() + 100, sizeof( buffer ) ) == 0 );

        RemoveTree( dir );
    }

    void TestCustomTextSources()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Low\n" } );
        files.push_back( ArchiveFile{ "CustomText.ini",
            "[CustomText]\n"
            "ROOT_ONLY=root-low\n"
            "SHARED=root-low\n"
            "LANG_PRIORITY=root-low\n" } );
        files.push_back( ArchiveFile{ "CustomText/CustomText.ini",
            "[CustomText]\n"
            "GENERIC_ONLY=generic-low\n"
            "LANG_PRIORITY=generic-low\n" } );
        files.push_back( ArchiveFile{ "CustomText/English.ini",
            "[CustomText]\n"
            "LANG_ONLY=lang-low\n"
            "LANG_PRIORITY=lang-low\n" } );
        CHECK( writer.Write( dir + "/low.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=High\n" } );
        files.push_back( ArchiveFile{ "CustomText.ini",
            "[CustomText]\n"
            "HIGH_ROOT=high\n"
            "SHARED=high\n" } );
        CHECK( writer.Write( dir + "/high.lmlm", files ) );

        MobileModLoader::ModContent lowContent;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/low.lmlm" ), lowContent, error ) );
        CHECK_EQ( static_cast< unsigned int >(
                      lowContent.customTextFiles.size() ), 3u );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "low.lmlm", true ) );
        CHECK( manager.SetModEnabled( "high.lmlm", true ) );
        CHECK( manager.SetLoadOrder( { "low.lmlm", "high.lmlm" } ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );

        std::string value;
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "ROOT_ONLY", value ) );
        CHECK_EQ( value, std::string( "root-low" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "GENERIC_ONLY", value ) );
        CHECK_EQ( value, std::string( "generic-low" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "LANG_ONLY", value ) );
        CHECK_EQ( value, std::string( "lang-low" ) );
        // Within one mod: language-specific > CustomText/CustomText.ini > root.
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "LANG_PRIORITY", value ) );
        CHECK_EQ( value, std::string( "lang-low" ) );
        // Across mods: higher priority mod wins, even from its root file.
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "SHARED", value ) );
        CHECK_EQ( value, std::string( "high" ) );
        CHECK( MobileModLoader::GetCustomTextOverride( "English", "HIGH_ROOT", value ) );
        CHECK_EQ( value, std::string( "high" ) );
        // Generic/root files apply to any selected language.
        CHECK( MobileModLoader::GetCustomTextOverride( "Spanish", "ROOT_ONLY", value ) );
        CHECK_EQ( value, std::string( "root-low" ) );
        CHECK( !MobileModLoader::GetCustomTextOverride( "Spanish", "LANG_ONLY", value ) );
        CHECK( !MobileModLoader::GetCustomTextOverride( "English", "MISSING", value ) );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestVfsGeneratedContent()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Raw\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     "RAW_REWARDS" } );
        CHECK( writer.Write( dir + "/raw.lmlm", files ) );

        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/raw.lmlm" ), content, error ) );
        MobileModLoader::VirtualFileSystem vfs;
        vfs.Mount( content, 0 );
        std::vector< MobileModLoader::ModContent > contents( 1, content );
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        CHECK( snapshot->Build( vfs, contents, error ) );

        MobileModLoader::VfsFile resolved;
        CHECK( snapshot->Resolve( "scripts/missions/rewards.mfk", resolved ) );
        CHECK( !resolved.generated );
        snapshot->SetGeneratedFile( "scripts/missions/rewards.mfk",
                                    "GENERATED_REWARDS", "RewardsComposer" );
        CHECK( snapshot->Resolve( "scripts\\missions\\rewards.mfk", resolved ) );
        CHECK( resolved.generated );
        CHECK_EQ( resolved.modFileName, std::string( "RewardsComposer" ) );
        CHECK_EQ( resolved.size, static_cast< unsigned long long >( 17u ) );

        MobileModLoader::VfsFileHandle handle;
        CHECK( MobileModLoader::VfsSnapshot::Open(
            snapshot, "scripts/missions/rewards.mfk", handle, error ) );
        CHECK( handle.IsValid() );
        std::vector< unsigned char > data;
        CHECK( handle.Read( data, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ),
                  std::string( "GENERATED_REWARDS" ) );
        char range[ 5 ];
        CHECK( handle.ReadRange( 2, range, sizeof( range ), error ) );
        CHECK_EQ( std::string( range, sizeof( range ) ),
                  std::string( "NERAT" ) );

        MML_RadSource* source = NULL;
        unsigned int size = 0;
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "scripts\\missions\\rewards.mfk",
                      &source, &size, error ),
                  MobileModLoader::RadSourceCreated );
        CHECK( source != NULL );
        CHECK_EQ( size, 17u );
        std::vector< unsigned char > bytes( size );
        CHECK( MML_RadSourceRead( source, 0, &bytes[ 0 ], size ) );
        CHECK_EQ( std::string( bytes.begin(), bytes.end() ),
                  std::string( "GENERATED_REWARDS" ) );
        MML_RadSourceRelease( source );
        source = NULL;

        snapshot->SuppressPath( "scripts/missions/rewards.mfk" );
        CHECK( !snapshot->Resolve( "scripts/missions/rewards.mfk", resolved ) );
        CHECK_EQ( MobileModLoader::CreateRadSource(
                      snapshot, "scripts/missions/rewards.mfk",
                      &source, &size, error ),
                  MobileModLoader::RadSourceNotHandled );
        CHECK( source == NULL );

        RemoveTree( dir );
    }

    void TestRewardScriptComposition()
    {
#if !defined( _WIN32 )
        const std::string gameRoot = MakeTempDir();
        const std::string gameRootNoBase = MakeTempDir();
        const std::string modsDir = MakeTempDir();
        CHECK( !gameRoot.empty() && !gameRootNoBase.empty() && !modsDir.empty() );
        if( gameRoot.empty() || gameRootNoBase.empty() || modsDir.empty() )
        {
            return;
        }
        CHECK( MakeDirs( gameRoot, "scripts/missions" ) );
        CHECK( WriteFile( gameRoot + "/scripts/missions/rewards.mfk",
                          DefaultsOnlyRewardScript() ) );
        CHECK( WriteFile( gameRoot + "/scripts/missions/e3rwrds.mfk",
                          DefaultsOnlyRewardScript() ) );

        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Partial\nInternalName=PartialMod\n"
            "RequiredHack=CustomFiles\n" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/missions/rewards.mfk",
            RewardLine( "m_extra", "art\\chars\\m_extra_m.p3d", "skin",
                        "forsale", 1, 75, "interior" ) + "\n" +
            RewardLine( "Mix_Name", "art\\chars\\mix_name_m.p3d", "skin",
                        "forsale", 1, 80, "interior" ) } );
        CHECK( writer.Write( modsDir + "/partial.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=E3\nInternalName=E3Mod\n"
            "RequiredHack=CustomFiles\n" } );
        files.push_back( ArchiveFile{ "AdditionalFiles/scripts/missions/e3rwrds.mfk",
            RewardLine( "e3_extra", "art\\chars\\e3_extra_m.p3d", "skin",
                        "forsale", 2, 80, "interior" ) } );
        CHECK( writer.Write( modsDir + "/e3.lmlm", files ) );

        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=Full\nRequiredHack=CustomFiles\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                                     SelfContainedRewardScript( 7 ) } );
        CHECK( writer.Write( modsDir + "/full.lmlm", files ) );

        const char* oldRoot = std::getenv( "SHAR_GAME_ROOT" );
        const std::string oldRootValue = oldRoot != NULL ? oldRoot : "";
        const bool hadOldRoot = oldRoot != NULL;
        setenv( "SHAR_GAME_ROOT", gameRoot.c_str(), 1 );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( modsDir );
        manager.LoadModSettings( modsDir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "partial.lmlm", true ) );
        CHECK( manager.SetModEnabled( "e3.lmlm", true ) );
        CHECK( manager.SetModEnabled( "full.lmlm", false ) );

        MobileModLoader::ModContentRegistry& registry =
            MobileModLoader::ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );

        std::shared_ptr< const MobileModLoader::VfsSnapshot > snapshot =
            registry.GetSnapshot();
        MobileModLoader::VfsFileHandle handle;
        std::string error;
        CHECK( MobileModLoader::VfsSnapshot::Open(
            snapshot, "scripts/missions/rewards.mfk", handle, error ) );
        std::vector< unsigned char > data;
        CHECK( handle.Read( data, error ) );
        const std::string composed( data.begin(), data.end() );
        CHECK( composed.find( "def_skin" ) != std::string::npos );
        CHECK( composed.find( "def_car" ) != std::string::npos );
        CHECK( composed.find( "m_extra" ) != std::string::npos );

        // e3rwrds.mfk uses the same composition path.
        CHECK( MobileModLoader::VfsSnapshot::Open(
            snapshot, "scripts/missions/e3rwrds.mfk", handle, error ) );
        data.clear();
        CHECK( handle.Read( data, error ) );
        const std::string composedE3( data.begin(), data.end() );
        CHECK( composedE3.find( "def_skin" ) != std::string::npos );
        CHECK( composedE3.find( "e3_extra" ) != std::string::npos );

        // Stable identity for a mod-provided sale reward.
        std::string stableId;
        std::string canonicalKey;
        CHECK( MobileModLoader::GetRewardStableIdForPurchase(
            1, "m_extra", "skin", stableId, canonicalKey ) );
        CHECK_EQ( stableId.size(), static_cast< std::size_t >( 32 ) );
        CHECK( canonicalKey.find( "mod=partialmod|reward=m_extra|type=skin|level=1" ) !=
               std::string::npos );
        CHECK( !MobileModLoader::GetRewardStableIdForPurchase(
            1, "def_skin", "skin", stableId, canonicalKey ) );

        // Sidecar save/load/merge/delete in the active game root.
        MobileModLoader::RewardSidecarMetadata metadata;
        metadata.magicNumber = 1978;
        metadata.year = 2026;
        metadata.month = 12;
        metadata.day = 18;
        metadata.hour = 12;
        metadata.minute = 0;
        metadata.second = 0;
        metadata.level = 1;
        metadata.mission = 1;
        metadata.fileSize = 7140;

        MobileModLoader::RewardPurchaseEntry purchase;
        purchase.level = 1;
        purchase.name = "m_extra";
        purchase.type = "skin";
        std::vector< MobileModLoader::RewardPurchaseEntry > purchases;
        purchases.push_back( purchase );
        std::string sidecarMessage;
        CHECK( MobileModLoader::SaveRewardSidecar(
            "Save1", metadata, NULL, purchases, sidecarMessage ) );
        const std::string sidecarPath =
            MobileModLoader::GetRewardSidecarPath( "Save1" );
        CHECK( sidecarPath.find( gameRoot ) != std::string::npos );
        CHECK( sidecarPath.find( "Save1.mmlext" ) != std::string::npos );
        CHECK( FileExists( sidecarPath ) );

        std::vector< MobileModLoader::RewardPurchaseEntry > loaded;
        CHECK( MobileModLoader::LoadRewardSidecar(
            "Save1", metadata, loaded, sidecarMessage ) );
        CHECK_EQ( loaded.size(), static_cast< std::size_t >( 1 ) );
        if( loaded.size() == 1 )
        {
            CHECK_EQ( loaded[ 0 ].level, 1 );
            CHECK_EQ( loaded[ 0 ].name, std::string( "m_extra" ) );
            CHECK_EQ( loaded[ 0 ].type, std::string( "skin" ) );
        }

        // Saving with no current purchases still preserves the existing
        // record when the previous identity matches (disabled mod case).
        std::vector< MobileModLoader::RewardPurchaseEntry > none;
        CHECK( MobileModLoader::SaveRewardSidecar(
            "Save1", metadata, &metadata, none, sidecarMessage ) );
        loaded.clear();
        CHECK( MobileModLoader::LoadRewardSidecar(
            "Save1", metadata, loaded, sidecarMessage ) );
        CHECK_EQ( loaded.size(), static_cast< std::size_t >( 1 ) );

        // A different save identity does not receive the sidecar's records.
        MobileModLoader::RewardSidecarMetadata other = metadata;
        other.second++;
        loaded.clear();
        CHECK( !MobileModLoader::LoadRewardSidecar(
            "Save1", other, loaded, sidecarMessage ) );
        CHECK( loaded.empty() );

        CHECK( MobileModLoader::DeleteRewardSidecar( "Save1" ) );
        CHECK( !FileExists( sidecarPath ) );

        // Mixed-case reward names round-trip with their original spelling
        // even though the canonical key normalizes them to lowercase.
        std::string mixedStableId;
        std::string mixedCanonicalKey;
        CHECK( MobileModLoader::GetRewardStableIdForPurchase(
            1, "Mix_Name", "skin", mixedStableId, mixedCanonicalKey ) );
        CHECK( mixedCanonicalKey.find( "reward=mix_name|type=skin|level=1" ) !=
               std::string::npos );
        purchases.clear();
        MobileModLoader::RewardPurchaseEntry mixedPurchase;
        mixedPurchase.level = 1;
        mixedPurchase.name = "Mix_Name";
        mixedPurchase.type = "skin";
        purchases.push_back( mixedPurchase );
        CHECK( MobileModLoader::SaveRewardSidecar(
            "Save2", metadata, NULL, purchases, sidecarMessage ) );
        loaded.clear();
        CHECK( MobileModLoader::LoadRewardSidecar(
            "Save2", metadata, loaded, sidecarMessage ) );
        CHECK_EQ( loaded.size(), static_cast< std::size_t >( 1 ) );
        if( loaded.size() == 1 )
        {
            CHECK_EQ( loaded[ 0 ].level, 1 );
            CHECK_EQ( loaded[ 0 ].name, std::string( "Mix_Name" ) );
            CHECK_EQ( loaded[ 0 ].type, std::string( "skin" ) );
        }
        CHECK( MobileModLoader::DeleteRewardSidecar( "Save2" ) );
        CHECK( !FileExists( MobileModLoader::GetRewardSidecarPath( "Save2" ) ) );

        // Without the original base, a self-contained script remains mounted.
        setenv( "SHAR_GAME_ROOT", gameRootNoBase.c_str(), 1 );
        CHECK( manager.SetModEnabled( "e3.lmlm", false ) );
        CHECK( manager.SetLoadOrder( { "partial.lmlm", "full.lmlm" } ) );
        CHECK( manager.SetModEnabled( "full.lmlm", true ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        CHECK( MobileModLoader::VfsSnapshot::Open(
            registry.GetSnapshot(), "scripts/missions/rewards.mfk",
            handle, error ) );
        data.clear();
        CHECK( handle.Read( data, error ) );
        const std::string rawFull( data.begin(), data.end() );
        CHECK( rawFull.find( "mod07_a" ) != std::string::npos );

        // A partial replacement is suppressed when no original base exists.
        CHECK( manager.SetModEnabled( "full.lmlm", false ) );
        CHECK( registry.RefreshIfNeeded( manager ) ==
               MobileModLoader::RefreshResult::Published );
        MobileModLoader::VfsFile resolved;
        CHECK( !registry.GetSnapshot()->Resolve(
            "scripts/missions/rewards.mfk", resolved ) );

        if( hadOldRoot )
        {
            setenv( "SHAR_GAME_ROOT", oldRootValue.c_str(), 1 );
        }
        else
        {
            unsetenv( "SHAR_GAME_ROOT" );
        }
        manager.SetModsDirectory( std::string() );
        RemoveTree( gameRoot );
        RemoveTree( gameRootNoBase );
        RemoveTree( modsDir );
#endif
    }

    MobileModLoader::ModContent LoadJointTestContent(
        const std::string& dir, const std::string& fileName,
        const std::vector< ArchiveFile >& files )
    {
        LspaWriter writer;
        CHECK( writer.Write( dir + "/" + fileName, files ) );
        MobileModLoader::ModContent content;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( dir + "/" + fileName ), content, error ) );
        return content;
    }

    std::shared_ptr< MobileModLoader::VfsSnapshot > BuildJointTestSnapshot(
        const std::vector< MobileModLoader::ModContent >& contents )
    {
        MobileModLoader::VirtualFileSystem vfs;
        for( std::size_t i = 0; i < contents.size(); ++i )
        {
            vfs.Mount( contents[ i ], static_cast< int >( i ) );
        }
        std::shared_ptr< MobileModLoader::VfsSnapshot > snapshot(
            new MobileModLoader::VfsSnapshot() );
        std::string error;
        CHECK( snapshot->Build( vfs, contents, error ) );
        return snapshot;
    }

    MobileModLoader::CompatibilityInputMod MakeJointTestInput(
        const std::string& fileName, bool enabled, bool valid )
    {
        MobileModLoader::CompatibilityInputMod input;
        input.fileName = fileName;
        input.enabled = enabled;
        input.valid = valid;
        return input;
    }

    void AddJointTestDeclaration( MobileModLoader::CompatibilityInputMod& mod,
                                  MobileModLoader::ModDeclarationKind kind,
                                  const std::string& value )
    {
        MobileModLoader::ModDeclaration declaration;
        declaration.kind = kind;
        declaration.value = value;
        declaration.section = "Miscellaneous";
        declaration.sectionIndex = 0;
        mod.metadata.declarations.push_back( declaration );
    }

    std::size_t FindJointTestAssessment(
        const MobileModLoader::JointCompatibilityReport& report,
        const std::string& fileName )
    {
        const std::string wanted =
            MobileModLoader::PathUtils::ToLowerAscii( fileName );
        for( std::size_t i = 0; i < report.mods.size(); ++i )
        {
            if( MobileModLoader::PathUtils::ToLowerAscii(
                    report.mods[ i ].fileName ) == wanted )
            {
                return i;
            }
        }
        return MobileModLoader::kJointNoIndex;
    }

    const MobileModLoader::JointCollision* FindJointTestCollision(
        const MobileModLoader::JointCompatibilityReport& report,
        MobileModLoader::JointCollisionSurface surface,
        const std::string& path )
    {
        const std::string wanted =
            MobileModLoader::PathUtils::ToLowerAscii( path );
        for( std::size_t i = 0; i < report.collisions.size(); ++i )
        {
            const MobileModLoader::JointCollision& collision =
                report.collisions[ i ];
            if( collision.surface == surface &&
                MobileModLoader::PathUtils::ToLowerAscii(
                    collision.path ) == wanted )
            {
                return &collision;
            }
        }
        return NULL;
    }

    bool HasJointTestConsistency(
        const MobileModLoader::JointCompatibilityReport& report,
        MobileModLoader::JointConsistencyCode code,
        const std::string& fileName )
    {
        const std::string wanted =
            MobileModLoader::PathUtils::ToLowerAscii( fileName );
        for( std::size_t i = 0; i < report.consistency.size(); ++i )
        {
            if( report.consistency[ i ].code == code &&
                MobileModLoader::PathUtils::ToLowerAscii(
                    report.consistency[ i ].fileName ) == wanted )
            {
                return true;
            }
        }
        return false;
    }

    bool SameJointTestDiagnostic(
        const MobileModLoader::CompatibilityDiagnostic& a,
        const MobileModLoader::CompatibilityDiagnostic& b )
    {
        if( a.code != b.code || a.severity != b.severity ||
            a.sourceMod != b.sourceMod ||
            a.declaringMod != b.declaringMod ||
            a.relatedMod != b.relatedMod ||
            a.relatedHack != b.relatedHack ||
            a.hasDeclaration != b.hasDeclaration ||
            a.optional != b.optional || a.depth != b.depth ||
            a.path != b.path || a.relatedMods != b.relatedMods ||
            a.message != b.message )
        {
            return false;
        }
        if( a.hasDeclaration )
        {
            if( a.declaration.kind != b.declaration.kind ||
                a.declaration.value != b.declaration.value ||
                a.declaration.section != b.declaration.section ||
                a.declaration.sectionIndex != b.declaration.sectionIndex )
            {
                return false;
            }
        }
        return true;
    }

    bool SameJointTestCompatibility(
        const MobileModLoader::CompatibilityReport& a,
        const MobileModLoader::CompatibilityReport& b )
    {
        if( a.mods.size() != b.mods.size() )
        {
            return false;
        }
        for( std::size_t i = 0; i < a.mods.size(); ++i )
        {
            if( a.mods[ i ].fileName != b.mods[ i ].fileName ||
                a.mods[ i ].diagnostics.size() !=
                    b.mods[ i ].diagnostics.size() )
            {
                return false;
            }
            for( std::size_t d = 0;
                 d < a.mods[ i ].diagnostics.size(); ++d )
            {
                if( !SameJointTestDiagnostic(
                        a.mods[ i ].diagnostics[ d ],
                        b.mods[ i ].diagnostics[ d ] ) )
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool SameJointTestParticipant(
        const MobileModLoader::JointParticipant& a,
        const MobileModLoader::JointParticipant& b )
    {
        return a.modFileName == b.modFileName && a.modIndex == b.modIndex &&
               a.contentIndex == b.contentIndex &&
               a.archiveEntryPath == b.archiveEntryPath &&
               a.role == b.role;
    }

    bool SameJointTestReport(
        const MobileModLoader::JointCompatibilityReport& a,
        const MobileModLoader::JointCompatibilityReport& b )
    {
        if( a.snapshot.get() != b.snapshot.get() ||
            a.mods.size() != b.mods.size() ||
            a.collisions.size() != b.collisions.size() ||
            a.consistency.size() != b.consistency.size() ||
            !SameJointTestCompatibility( a.compatibility, b.compatibility ) )
        {
            return false;
        }
        for( std::size_t i = 0; i < a.mods.size(); ++i )
        {
            if( a.mods[ i ].fileName != b.mods[ i ].fileName ||
                a.mods[ i ].state != b.mods[ i ].state ||
                a.mods[ i ].compatibilityModIndex !=
                    b.mods[ i ].compatibilityModIndex ||
                a.mods[ i ].inSnapshot != b.mods[ i ].inSnapshot ||
                a.mods[ i ].contentIndex != b.mods[ i ].contentIndex )
            {
                return false;
            }
        }
        for( std::size_t i = 0; i < a.consistency.size(); ++i )
        {
            if( a.consistency[ i ].code != b.consistency[ i ].code ||
                a.consistency[ i ].severity != b.consistency[ i ].severity ||
                a.consistency[ i ].fileName != b.consistency[ i ].fileName ||
                a.consistency[ i ].message != b.consistency[ i ].message )
            {
                return false;
            }
        }
        for( std::size_t i = 0; i < a.collisions.size(); ++i )
        {
            const MobileModLoader::JointCollision& ca = a.collisions[ i ];
            const MobileModLoader::JointCollision& cb = b.collisions[ i ];
            if( ca.surface != cb.surface || ca.path != cb.path ||
                ca.classification != cb.classification ||
                ca.reason != cb.reason || ca.resolution != cb.resolution ||
                ca.severity != cb.severity || ca.rationale != cb.rationale ||
                ca.hasVfsConflict != cb.hasVfsConflict ||
                ca.vfsConflictIndex != cb.vfsConflictIndex ||
                ca.participants.size() != cb.participants.size() )
            {
                return false;
            }
            for( std::size_t p = 0; p < ca.participants.size(); ++p )
            {
                if( !SameJointTestParticipant( ca.participants[ p ],
                                               cb.participants[ p ] ) )
                {
                    return false;
                }
            }
        }
        return true;
    }

    bool SameJointTestVfsFile( const MobileModLoader::VfsFile& a,
                               const MobileModLoader::VfsFile& b )
    {
        return a.path == b.path && a.key == b.key &&
               a.archiveEntryPath == b.archiveEntryPath &&
               a.modFileName == b.modFileName &&
               a.archivePath == b.archivePath && a.size == b.size &&
               a.offset == b.offset && a.priority == b.priority &&
               a.sourceRoot == b.sourceRoot &&
               a.sourceRank == b.sourceRank && a.generated == b.generated;
    }

    void TestJointCompatibilityInventoryAndConsistency()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent enabledContent = LoadJointTestContent(
            dir, "enabled.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Enabled\n" },
                ArchiveFile{ "CustomFiles/art/enabled_only.p3d", "E" } } );
        const ModContent disabledContent = LoadJointTestContent(
            dir, "disabled.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Disabled\n" },
                ArchiveFile{ "CustomFiles/art/disabled_only.p3d", "D" } } );
        const ModContent invalidContent = LoadJointTestContent(
            dir, "invalid.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Invalid\n" },
                ArchiveFile{ "CustomFiles/art/invalid_only.p3d", "I" } } );
        const ModContent consumerContent = LoadJointTestContent(
            dir, "consumer.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Consumer\n" },
                ArchiveFile{ "CustomFiles/art/consumer_only.p3d", "C" } } );
        const ModContent ambAContent = LoadJointTestContent(
            dir, "amb_a.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=AmbA\n" },
                ArchiveFile{ "CustomFiles/art/amb_a.p3d", "A" } } );
        const ModContent ambBContent = LoadJointTestContent(
            dir, "amb_b.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=AmbB\n" },
                ArchiveFile{ "CustomFiles/art/amb_b.p3d", "B" } } );

        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ enabledContent, consumerContent,
                                           ambAContent, ambBContent } );

        CompatibilityInputMod enabled =
            MakeJointTestInput( "enabled.lmlm", true, true );
        AddJointTestDeclaration( enabled,
            ModDeclarationKind::RequiredMod, "disabled.lmlm" );
        AddJointTestDeclaration( enabled,
            ModDeclarationKind::RequiredMod, "invalid.lmlm" );
        CompatibilityInputMod disabled =
            MakeJointTestInput( "disabled.lmlm", false, true );
        CompatibilityInputMod invalid =
            MakeJointTestInput( "invalid.lmlm", true, false );
        CompatibilityInputMod consumer =
            MakeJointTestInput( "consumer.lmlm", true, true );
        AddJointTestDeclaration( consumer,
            ModDeclarationKind::RequiredMod, "SameName" );
        CompatibilityInputMod ambA =
            MakeJointTestInput( "amb_a.lmlm", true, true );
        ambA.metadata.internalName = "SameName";
        CompatibilityInputMod ambB =
            MakeJointTestInput( "amb_b.lmlm", true, true );
        ambB.metadata.internalName = "SameName";

        JointCompatibilityInput input;
        input.snapshot = snapshot;
        input.installedMods = { ambB, disabled, consumer, enabled, invalid,
                                ambA };
        const JointCompatibilityEvaluator evaluator(
            HackRegistry::GetInstance() );
        const JointCompatibilityReport report = evaluator.Evaluate( input );

        CHECK_EQ( static_cast< unsigned int >( report.mods.size() ), 6u );
        const std::size_t enabledIndex =
            FindJointTestAssessment( report, "enabled.lmlm" );
        const std::size_t disabledIndex =
            FindJointTestAssessment( report, "disabled.lmlm" );
        const std::size_t invalidIndex =
            FindJointTestAssessment( report, "invalid.lmlm" );
        const std::size_t consumerIndex =
            FindJointTestAssessment( report, "consumer.lmlm" );
        CHECK( enabledIndex != kJointNoIndex );
        CHECK( disabledIndex != kJointNoIndex );
        CHECK( invalidIndex != kJointNoIndex );
        CHECK( consumerIndex != kJointNoIndex );
        if( enabledIndex == kJointNoIndex ||
            disabledIndex == kJointNoIndex ||
            invalidIndex == kJointNoIndex ||
            consumerIndex == kJointNoIndex )
        {
            RemoveTree( dir );
            return;
        }

        CHECK( report.mods[ enabledIndex ].state ==
               JointModState::ValidEnabled );
        CHECK( report.mods[ disabledIndex ].state ==
               JointModState::ValidDisabled );
        CHECK( report.mods[ invalidIndex ].state ==
               JointModState::Invalid );
        CHECK( report.mods[ enabledIndex ].inSnapshot );
        CHECK( report.mods[ disabledIndex ].inSnapshot == false );
        CHECK( report.mods[ invalidIndex ].inSnapshot == false );
        CHECK( report.mods[ enabledIndex ].contentIndex != kJointNoIndex );
        CHECK_EQ( report.mods[ disabledIndex ].contentIndex, kJointNoIndex );
        CHECK_EQ( report.mods[ invalidIndex ].contentIndex, kJointNoIndex );

        for( std::size_t i = 0; i < report.mods.size(); ++i )
        {
            const std::size_t compatibilityIndex =
                report.mods[ i ].compatibilityModIndex;
            CHECK( compatibilityIndex < report.compatibility.mods.size() );
            if( compatibilityIndex < report.compatibility.mods.size() )
            {
                CHECK_EQ( report.mods[ i ].fileName,
                          report.compatibility.mods[ compatibilityIndex ].fileName );
            }
            if( report.mods[ i ].inSnapshot )
            {
                CHECK( report.mods[ i ].contentIndex <
                       snapshot->GetContents().size() );
                if( report.mods[ i ].contentIndex <
                    snapshot->GetContents().size() )
                {
                    CHECK_EQ( report.mods[ i ].fileName,
                              snapshot->GetContents()[
                                  report.mods[ i ].contentIndex ].modFileName );
                }
            }
        }

        const ModCompatibilityReport* enabledReport =
            report.compatibility.Find( "enabled.lmlm" );
        CHECK( enabledReport != NULL );
        if( enabledReport != NULL )
        {
            CHECK( enabledReport->HasCode(
                DiagnosticCode::RequirementDisabled ) );
            CHECK( enabledReport->HasCode(
                DiagnosticCode::RequirementUnusable ) );
        }
        const ModCompatibilityReport* consumerReport =
            report.compatibility.Find( "consumer.lmlm" );
        CHECK( consumerReport != NULL );
        if( consumerReport != NULL )
        {
            CHECK( consumerReport->HasCode(
                DiagnosticCode::RequirementAmbiguous ) );
            bool foundAmbiguous = false;
            for( std::size_t d = 0;
                 d < consumerReport->diagnostics.size(); ++d )
            {
                const CompatibilityDiagnostic& diagnostic =
                    consumerReport->diagnostics[ d ];
                if( diagnostic.code == DiagnosticCode::RequirementAmbiguous )
                {
                    foundAmbiguous = true;
                    CHECK_EQ( static_cast< unsigned int >(
                                  diagnostic.relatedMods.size() ), 2u );
                    if( diagnostic.relatedMods.size() == 2 )
                    {
                        CHECK_EQ( diagnostic.relatedMods[ 0 ],
                                  std::string( "amb_a.lmlm" ) );
                        CHECK_EQ( diagnostic.relatedMods[ 1 ],
                                  std::string( "amb_b.lmlm" ) );
                    }
                }
            }
            CHECK( foundAmbiguous );
        }

        // The joint report reuses the engine result verbatim.
        CompatibilityEngine directEngine( HackRegistry::GetInstance() );
        const CompatibilityReport direct =
            directEngine.Evaluate( input.installedMods );
        CHECK( SameJointTestCompatibility( direct, report.compatibility ) );

        CHECK( report.consistency.empty() );
        CHECK( report.snapshot.get() == snapshot.get() );
        for( std::size_t i = 0; i < report.collisions.size(); ++i )
        {
            CHECK( report.collisions[ i ].surface !=
                   JointCollisionSurface::VfsMountedPath );
        }

        // No snapshot: inventory and compatibility still work, without
        // snapshot-based consistency or collisions.
        JointCompatibilityInput absentInput;
        absentInput.installedMods = input.installedMods;
        const JointCompatibilityReport absent =
            evaluator.Evaluate( absentInput );
        CHECK( absent.snapshot.get() == NULL );
        CHECK( absent.consistency.empty() );
        CHECK( absent.collisions.empty() );
        CHECK_EQ( static_cast< unsigned int >( absent.mods.size() ), 6u );
        for( std::size_t i = 0; i < absent.mods.size(); ++i )
        {
            CHECK( !absent.mods[ i ].inSnapshot );
            CHECK_EQ( absent.mods[ i ].contentIndex, kJointNoIndex );
        }
        CHECK( SameJointTestCompatibility( direct, absent.compatibility ) );

        // Snapshot stale relative to inventory: a disabled mod is still in
        // the old snapshot, a new enabled mod is absent, and the raw snapshot
        // conflict must not be presented as a current joint collision.
        const ModContent staleA = LoadJointTestContent(
            dir, "stale_a.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=StaleA\n" },
                ArchiveFile{ "CustomFiles/art/old_shared.p3d", "OLD_A" } } );
        const ModContent staleB = LoadJointTestContent(
            dir, "stale_b.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=StaleB\n" },
                ArchiveFile{ "CustomFiles/art/old_shared.p3d", "OLD_B" } } );
        const std::shared_ptr< VfsSnapshot > staleSnapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ staleA, staleB } );
        CHECK_EQ( staleSnapshot->GetConflicts().size(),
                  static_cast< std::size_t >( 1 ) );

        JointCompatibilityInput staleInput;
        staleInput.snapshot = staleSnapshot;
        staleInput.installedMods = {
            MakeJointTestInput( "stale_a.lmlm", true, true ),
            MakeJointTestInput( "stale_b.lmlm", false, true ),
            MakeJointTestInput( "new_mod.lmlm", true, true )
        };
        const JointCompatibilityReport stale =
            evaluator.Evaluate( staleInput );
        CHECK( HasJointTestConsistency( stale,
            JointConsistencyCode::EnabledValidModMissingFromSnapshot,
            "new_mod.lmlm" ) );
        CHECK( HasJointTestConsistency( stale,
            JointConsistencyCode::SnapshotContentWithoutEnabledValidMod,
            "stale_b.lmlm" ) );
        CHECK_EQ( stale.collisions.size(), static_cast< std::size_t >( 0 ) );

        // Duplicate installed identity.
        JointCompatibilityInput duplicateInstalledInput;
        duplicateInstalledInput.snapshot = snapshot;
        duplicateInstalledInput.installedMods = {
            MakeJointTestInput( "enabled.lmlm", true, true ),
            MakeJointTestInput( "enabled.lmlm", true, true )
        };
        const JointCompatibilityReport duplicateInstalled =
            evaluator.Evaluate( duplicateInstalledInput );
        CHECK( HasJointTestConsistency( duplicateInstalled,
            JointConsistencyCode::DuplicateInstalledIdentity,
            "enabled.lmlm" ) );
        CHECK_EQ( duplicateInstalled.mods.size(),
                  static_cast< std::size_t >( 2 ) );
        if( duplicateInstalled.mods.size() == 2 )
        {
            CHECK( duplicateInstalled.mods[ 0 ].compatibilityModIndex !=
                   duplicateInstalled.mods[ 1 ].compatibilityModIndex );
        }

        // Duplicate snapshot identity.
        const std::shared_ptr< VfsSnapshot > duplicateSnapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ enabledContent, enabledContent } );
        JointCompatibilityInput duplicateSnapshotInput;
        duplicateSnapshotInput.snapshot = duplicateSnapshot;
        duplicateSnapshotInput.installedMods = {
            MakeJointTestInput( "enabled.lmlm", true, true )
        };
        const JointCompatibilityReport duplicateInSnapshot =
            evaluator.Evaluate( duplicateSnapshotInput );
        CHECK( HasJointTestConsistency( duplicateInSnapshot,
            JointConsistencyCode::DuplicateSnapshotIdentity,
            "enabled.lmlm" ) );
        CHECK_EQ( duplicateInSnapshot.collisions.size(),
                  static_cast< std::size_t >( 0 ) );

        RemoveTree( dir );
    }

    void TestJointCompatibilityVfsAndRewards()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent low = LoadJointTestContent(
            dir, "low.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Low\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "LOW" } } );
        const ModContent high = LoadJointTestContent(
            dir, "high.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=High\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "HIGH" } } );
        const ModContent same = LoadJointTestContent(
            dir, "same.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Same\n" },
                ArchiveFile{ "CustomFiles/art/one.p3d", "CUSTOM" },
                ArchiveFile{ "AdditionalFiles/art/one.p3d", "ADDITIONAL" } } );
        const ModContent rewardLow = LoadJointTestContent(
            dir, "rew_low.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=RewLow\n" },
                ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                             "RAW_LOW" } } );
        const ModContent rewardHigh = LoadJointTestContent(
            dir, "rew_high.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=RewHigh\n" },
                ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                             "RAW_HIGH" } } );

        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot( std::vector< ModContent >{
                low, high, same, rewardLow, rewardHigh } );
        CHECK_EQ( snapshot->GetConflicts().size(),
                  static_cast< std::size_t >( 3 ) );

        JointCompatibilityInput input;
        input.snapshot = snapshot;
        input.installedMods = {
            MakeJointTestInput( "low.lmlm", true, true ),
            MakeJointTestInput( "high.lmlm", true, true ),
            MakeJointTestInput( "same.lmlm", true, true ),
            MakeJointTestInput( "rew_low.lmlm", true, true ),
            MakeJointTestInput( "rew_high.lmlm", true, true )
        };
        const JointCompatibilityEvaluator evaluator(
            HackRegistry::GetInstance() );
        const JointCompatibilityReport report = evaluator.Evaluate( input );
        CHECK( report.consistency.empty() );

        const JointCollision* generic = FindJointTestCollision( report,
            JointCollisionSurface::VfsMountedPath, "art/shared.p3d" );
        CHECK( generic != NULL );
        if( generic != NULL )
        {
            CHECK( generic->classification == JointCollisionClass::Undetermined );
            CHECK( generic->reason ==
                   JointCollisionReason::UnclassifiedVfsPath );
            CHECK( generic->resolution ==
                   JointResolutionOutcome::PriorityWinner );
            CHECK( generic->severity == DiagnosticSeverity::Warning );
            CHECK( generic->hasVfsConflict );
            CHECK( generic->vfsConflictIndex <
                   snapshot->GetConflicts().size() );
            CHECK_EQ( static_cast< unsigned int >(
                          generic->participants.size() ), 2u );
            if( generic->participants.size() == 2 )
            {
                CHECK_EQ( generic->participants[ 0 ].modFileName,
                          std::string( "high.lmlm" ) );
                CHECK( generic->participants[ 0 ].role ==
                       JointParticipantRole::Winner );
                CHECK_EQ( generic->participants[ 1 ].modFileName,
                          std::string( "low.lmlm" ) );
                CHECK( generic->participants[ 1 ].role ==
                       JointParticipantRole::Shadowed );
                for( std::size_t p = 0; p < generic->participants.size(); ++p )
                {
                    const JointParticipant& participant =
                        generic->participants[ p ];
                    CHECK( participant.modIndex < report.mods.size() );
                    CHECK( participant.contentIndex <
                           snapshot->GetContents().size() );
                    if( participant.modIndex < report.mods.size() &&
                        participant.contentIndex <
                            snapshot->GetContents().size() )
                    {
                        CHECK_EQ( participant.modFileName,
                                  report.mods[ participant.modIndex ].fileName );
                        CHECK_EQ( participant.modFileName,
                                  snapshot->GetContents()[
                                      participant.contentIndex ].modFileName );
                    }
                }
            }
        }

        const JointCollision* sameMod = FindJointTestCollision( report,
            JointCollisionSurface::VfsMountedPath, "art/one.p3d" );
        CHECK( sameMod != NULL );
        if( sameMod != NULL )
        {
            CHECK( sameMod->classification ==
                   JointCollisionClass::PriorityReplacement );
            CHECK( sameMod->reason ==
                   JointCollisionReason::SameModSourcePrecedence );
            CHECK( sameMod->resolution ==
                   JointResolutionOutcome::PriorityWinner );
            CHECK( sameMod->severity == DiagnosticSeverity::Info );
            CHECK( sameMod->hasVfsConflict );
            CHECK_EQ( static_cast< unsigned int >(
                          sameMod->participants.size() ), 2u );
            if( sameMod->participants.size() == 2 )
            {
                CHECK_EQ( sameMod->participants[ 0 ].modFileName,
                          std::string( "same.lmlm" ) );
                CHECK_EQ( sameMod->participants[ 0 ].archiveEntryPath,
                          std::string( "CustomFiles/art/one.p3d" ) );
                CHECK( sameMod->participants[ 0 ].role ==
                       JointParticipantRole::Winner );
                CHECK_EQ( sameMod->participants[ 1 ].modFileName,
                          std::string( "same.lmlm" ) );
                CHECK_EQ( sameMod->participants[ 1 ].archiveEntryPath,
                          std::string( "AdditionalFiles/art/one.p3d" ) );
                CHECK( sameMod->participants[ 1 ].role ==
                       JointParticipantRole::Shadowed );
            }
        }

        const JointCollision* rewardDirect = FindJointTestCollision( report,
            JointCollisionSurface::VfsMountedPath,
            "scripts/missions/rewards.mfk" );
        CHECK( rewardDirect != NULL );
        if( rewardDirect != NULL )
        {
            CHECK( rewardDirect->classification ==
                   JointCollisionClass::PotentialIncompatibility );
            CHECK( rewardDirect->reason ==
                   JointCollisionReason::RewardCompositionNotPublished );
            CHECK( rewardDirect->resolution ==
                   JointResolutionOutcome::PriorityWinner );
            CHECK( rewardDirect->severity == DiagnosticSeverity::Warning );
        }
        VfsFile resolved;
        CHECK( snapshot->Resolve( "scripts/missions/rewards.mfk", resolved ) );
        CHECK( !resolved.generated );
        CHECK_EQ( resolved.modFileName, std::string( "rew_high.lmlm" ) );

        // Composed reward script: the raw VFS conflict remains, while
        // Resolve() reports the generated result.
        const std::shared_ptr< VfsSnapshot > composedSnapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ rewardLow, rewardHigh } );
        composedSnapshot->SetGeneratedFile( "scripts/missions/rewards.mfk",
                                            "COMPOSED", "RewardsComposer" );
        JointCompatibilityInput rewardInput;
        rewardInput.snapshot = composedSnapshot;
        rewardInput.installedMods = {
            MakeJointTestInput( "rew_low.lmlm", true, true ),
            MakeJointTestInput( "rew_high.lmlm", true, true )
        };
        const JointCompatibilityReport composed =
            evaluator.Evaluate( rewardInput );
        const JointCollision* composedCollision = FindJointTestCollision(
            composed, JointCollisionSurface::VfsMountedPath,
            "scripts/missions/rewards.mfk" );
        CHECK( composedCollision != NULL );
        if( composedCollision != NULL )
        {
            CHECK( composedCollision->classification ==
                   JointCollisionClass::Mergeable );
            CHECK( composedCollision->reason ==
                   JointCollisionReason::ComposedRewardScript );
            CHECK( composedCollision->resolution ==
                   JointResolutionOutcome::Composed );
            CHECK( composedCollision->severity == DiagnosticSeverity::Info );
            CHECK( composedCollision->hasVfsConflict );
            CHECK_EQ( static_cast< unsigned int >(
                          composedCollision->participants.size() ), 2u );
            for( std::size_t p = 0;
                 p < composedCollision->participants.size(); ++p )
            {
                CHECK( composedCollision->participants[ p ].role ==
                       JointParticipantRole::CoexistingProvider );
            }
        }
        CHECK_EQ( composedSnapshot->GetConflicts().size(),
                  static_cast< std::size_t >( 1 ) );
        CHECK_EQ( composedSnapshot->GetConflicts()[ 0 ].candidates.size(),
                  static_cast< std::size_t >( 2 ) );
        CHECK( composedSnapshot->Resolve(
            "scripts/missions/rewards.mfk", resolved ) );
        CHECK( resolved.generated );
        CHECK_EQ( resolved.modFileName, std::string( "RewardsComposer" ) );

        // Suppressed reward script: raw conflict still exists but Resolve()
        // fails; this is not an automatic Error.
        const std::shared_ptr< VfsSnapshot > suppressedSnapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ rewardLow, rewardHigh } );
        suppressedSnapshot->SuppressPath( "scripts/missions/rewards.mfk" );
        JointCompatibilityInput suppressedInput;
        suppressedInput.snapshot = suppressedSnapshot;
        suppressedInput.installedMods = rewardInput.installedMods;
        const JointCompatibilityReport suppressed =
            evaluator.Evaluate( suppressedInput );
        const JointCollision* suppressedCollision = FindJointTestCollision(
            suppressed, JointCollisionSurface::VfsMountedPath,
            "scripts/missions/rewards.mfk" );
        CHECK( suppressedCollision != NULL );
        if( suppressedCollision != NULL )
        {
            CHECK( suppressedCollision->classification ==
                   JointCollisionClass::PotentialIncompatibility );
            CHECK( suppressedCollision->reason ==
                   JointCollisionReason::RewardCompositionNotPublished );
            CHECK( suppressedCollision->resolution ==
                   JointResolutionOutcome::Suppressed );
            CHECK( suppressedCollision->severity ==
                   DiagnosticSeverity::Warning );
        }
        CHECK_EQ( suppressedSnapshot->GetConflicts().size(),
                  static_cast< std::size_t >( 1 ) );
        CHECK_EQ( suppressedSnapshot->GetConflicts()[ 0 ].candidates.size(),
                  static_cast< std::size_t >( 2 ) );
        CHECK( !suppressedSnapshot->Resolve(
            "scripts/missions/rewards.mfk", resolved ) );

        // Same composition rule for the E3 reward script path.
        const ModContent e3Low = LoadJointTestContent(
            dir, "e3_low.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=E3Low\n" },
                ArchiveFile{ "CustomFiles/scripts/missions/e3rwrds.mfk",
                             "E3_LOW" } } );
        const ModContent e3High = LoadJointTestContent(
            dir, "e3_high.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=E3High\n" },
                ArchiveFile{ "CustomFiles/scripts/missions/e3rwrds.mfk",
                             "E3_HIGH" } } );
        const std::shared_ptr< VfsSnapshot > e3Snapshot =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ e3Low, e3High } );
        e3Snapshot->SuppressPath( "scripts/missions/e3rwrds.mfk" );
        JointCompatibilityInput e3Input;
        e3Input.snapshot = e3Snapshot;
        e3Input.installedMods = {
            MakeJointTestInput( "e3_low.lmlm", true, true ),
            MakeJointTestInput( "e3_high.lmlm", true, true )
        };
        const JointCompatibilityReport e3Report =
            evaluator.Evaluate( e3Input );
        const JointCollision* e3Collision = FindJointTestCollision( e3Report,
            JointCollisionSurface::VfsMountedPath,
            "scripts/missions/e3rwrds.mfk" );
        CHECK( e3Collision != NULL );
        if( e3Collision != NULL )
        {
            CHECK( e3Collision->reason ==
                   JointCollisionReason::RewardCompositionNotPublished );
            CHECK( e3Collision->resolution ==
                   JointResolutionOutcome::Suppressed );
        }

        RemoveTree( dir );
    }

    void TestJointCompatibilitySharedContent()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent low = LoadJointTestContent(
            dir, "low.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Low\n" },
                ArchiveFile{ "CustomDialogueCharacterCodes.ini",
                             "[CharacterCodes]\nlow=1\n" },
                ArchiveFile{ "OtherHack.ini", "[X]\nKey=low\n" },
                ArchiveFile{ "CustomText/English.ini",
                             "[CustomText]\nKEY=low\nLOW_ONLY=1\n" },
                ArchiveFile{ "CustomFiles.ini", "[PathHandlers]\n" },
                ArchiveFile{ "CustomFiles.lua", "print('low')" },
                ArchiveFile{ "Resources/shared.lua", "return 1" },
                ArchiveFile{ "Resources/only_low.lua", "return 2" },
                ArchiveFile{ "CustomFiles/art/low.p3d", "LOW" },
                ArchiveFile{ "Unknown/low.txt", "unknown" } } );
        const ModContent high = LoadJointTestContent(
            dir, "high.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=High\n" },
                ArchiveFile{ "CustomDialogueCharacterCodes.ini",
                             "[CharacterCodes]\nhigh=2\n" },
                ArchiveFile{ "OtherHack.ini", "[X]\nKey=high\n" },
                ArchiveFile{ "CustomText/English.ini",
                             "[CustomText]\nKEY=high\nHIGH_ONLY=2\n" },
                ArchiveFile{ "CustomFiles.ini", "[PathHandlers]\n" },
                ArchiveFile{ "CustomFiles.lua", "print('high')" },
                ArchiveFile{ "Resources/shared.lua", "return 3" },
                ArchiveFile{ "Resources/only_high.lua", "return 4" },
                ArchiveFile{ "CustomFiles/art/high.p3d", "HIGH" } } );

        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot( std::vector< ModContent >{ low, high } );
        JointCompatibilityInput input;
        input.snapshot = snapshot;
        input.installedMods = {
            MakeJointTestInput( "low.lmlm", true, true ),
            MakeJointTestInput( "high.lmlm", true, true )
        };
        const JointCompatibilityEvaluator evaluator(
            HackRegistry::GetInstance() );
        const JointCompatibilityReport report = evaluator.Evaluate( input );
        CHECK( report.consistency.empty() );
        CHECK( report.snapshot.get() == snapshot.get() );

        const JointCollision* additive = FindJointTestCollision( report,
            JointCollisionSurface::RootHackConfig,
            "CustomDialogueCharacterCodes.ini" );
        CHECK( additive != NULL );
        if( additive != NULL )
        {
            CHECK( additive->classification == JointCollisionClass::Mergeable );
            CHECK( additive->reason ==
                   JointCollisionReason::AdditiveHackConfiguration );
            CHECK( additive->resolution ==
                   JointResolutionOutcome::MergedByKey );
            CHECK( additive->severity == DiagnosticSeverity::Info );
            CHECK( additive->hasVfsConflict == false );
            CHECK_EQ( static_cast< unsigned int >(
                          additive->participants.size() ), 2u );
            for( std::size_t p = 0; p < additive->participants.size(); ++p )
            {
                CHECK( additive->participants[ p ].role ==
                       JointParticipantRole::CoexistingProvider );
            }
        }

        const JointCollision* otherHack = FindJointTestCollision( report,
            JointCollisionSurface::RootHackConfig, "OtherHack.ini" );
        CHECK( otherHack != NULL );
        if( otherHack != NULL )
        {
            CHECK( otherHack->classification ==
                   JointCollisionClass::Undetermined );
            CHECK( otherHack->reason ==
                   JointCollisionReason::SharedRootHackWithoutMergeContract );
            CHECK( otherHack->resolution ==
                   JointResolutionOutcome::PriorityWinner );
            CHECK( otherHack->severity == DiagnosticSeverity::Warning );
            CHECK_EQ( static_cast< unsigned int >(
                          otherHack->participants.size() ), 2u );
            if( otherHack->participants.size() == 2 )
            {
                CHECK_EQ( otherHack->participants[ 0 ].modFileName,
                          std::string( "high.lmlm" ) );
                CHECK( otherHack->participants[ 0 ].role ==
                       JointParticipantRole::Winner );
                CHECK_EQ( otherHack->participants[ 1 ].modFileName,
                          std::string( "low.lmlm" ) );
                CHECK( otherHack->participants[ 1 ].role ==
                       JointParticipantRole::Shadowed );
            }
        }

        const JointCollision* text = FindJointTestCollision( report,
            JointCollisionSurface::CustomTextFile, "CustomText/English.ini" );
        CHECK( text != NULL );
        if( text != NULL )
        {
            CHECK( text->classification == JointCollisionClass::Mergeable );
            CHECK( text->reason ==
                   JointCollisionReason::CustomTextKeyOverride );
            CHECK( text->resolution == JointResolutionOutcome::MergedByKey );
            CHECK( text->severity == DiagnosticSeverity::Info );
            CHECK_EQ( static_cast< unsigned int >(
                          text->participants.size() ), 2u );
        }

        const JointCollision* resources = FindJointTestCollision( report,
            JointCollisionSurface::PerModNamespace, "Resources/shared.lua" );
        CHECK( resources != NULL );
        if( resources != NULL )
        {
            CHECK( resources->classification ==
                   JointCollisionClass::Coexisting );
            CHECK( resources->reason ==
                   JointCollisionReason::PerModNamespace );
            CHECK( resources->resolution ==
                   JointResolutionOutcome::PerModNamespace );
            CHECK( resources->severity == DiagnosticSeverity::Info );
            CHECK_EQ( static_cast< unsigned int >(
                          resources->participants.size() ), 2u );
            if( resources->participants.size() == 2 )
            {
                CHECK_EQ( resources->participants[ 0 ].archiveEntryPath,
                          std::string( "Resources/shared.lua" ) );
            }
        }
        CHECK( FindJointTestCollision( report,
            JointCollisionSurface::PerModNamespace,
            "Resources/only_high.lua" ) == NULL );
        CHECK( FindJointTestCollision( report,
            JointCollisionSurface::PerModNamespace,
            "Resources/only_low.lua" ) == NULL );
        const JointCollision* customFilesIni = FindJointTestCollision(
            report, JointCollisionSurface::PerModNamespace,
            "CustomFiles.ini" );
        CHECK( customFilesIni != NULL );
        if( customFilesIni != NULL )
        {
            CHECK( customFilesIni->classification ==
                   JointCollisionClass::Coexisting );
            CHECK( customFilesIni->reason ==
                   JointCollisionReason::PerModNamespace );
        }
        CHECK( FindJointTestCollision( report,
            JointCollisionSurface::PerModNamespace,
            "CustomFiles.lua" ) != NULL );
        CHECK( FindJointTestCollision( report,
            JointCollisionSurface::PerModNamespace, "Meta.ini" ) != NULL );

        // Existing ContentFinding entries stay only in ModContent and are
        // referenced through the assessment's contentIndex.
        const std::size_t lowIndex =
            FindJointTestAssessment( report, "low.lmlm" );
        CHECK( lowIndex != kJointNoIndex );
        if( lowIndex != kJointNoIndex )
        {
            const JointModAssessment& assessment = report.mods[ lowIndex ];
            CHECK( assessment.inSnapshot );
            CHECK( assessment.contentIndex < snapshot->GetContents().size() );
            if( assessment.contentIndex < snapshot->GetContents().size() )
            {
                const ModContent& content =
                    snapshot->GetContents()[ assessment.contentIndex ];
                CHECK_EQ( content.findings.size(),
                          static_cast< std::size_t >( 1 ) );
                if( content.findings.size() == 1 )
                {
                    CHECK( content.findings[ 0 ].code ==
                           ContentFindingCode::UnknownRoot );
                    CHECK_EQ( content.findings[ 0 ].path,
                              std::string( "Unknown/low.txt" ) );
                    CHECK( content.findings[ 0 ].message.find(
                               "Unknown/low.txt" ) != std::string::npos );
                }
            }
        }
        for( std::size_t i = 0; i < report.collisions.size(); ++i )
        {
            CHECK( report.collisions[ i ].path.find( "Unknown/low.txt" ) ==
                   std::string::npos );
        }

        RemoveTree( dir );
    }

    void TestJointCompatibilityDeterminismAndPurity()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent low = LoadJointTestContent(
            dir, "low.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Low\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "LOW" },
                ArchiveFile{ "CustomDialogueCharacterCodes.ini",
                             "[CharacterCodes]\nlow=1\n" },
                ArchiveFile{ "CustomText/English.ini",
                             "[CustomText]\nKEY=low\n" },
                ArchiveFile{ "Resources/shared.lua", "return 1" },
                ArchiveFile{ "Unknown/low.txt", "unknown" },
                ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                             "RAW_LOW" },
                ArchiveFile{ "CustomFiles/scripts/missions/e3rwrds.mfk",
                             "E3_LOW" } } );
        const ModContent high = LoadJointTestContent(
            dir, "high.lmlm", {
                ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=High\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "HIGH" },
                ArchiveFile{ "CustomDialogueCharacterCodes.ini",
                             "[CharacterCodes]\nhigh=2\n" },
                ArchiveFile{ "CustomText/English.ini",
                             "[CustomText]\nKEY=high\n" },
                ArchiveFile{ "Resources/shared.lua", "return 2" },
                ArchiveFile{ "CustomFiles/scripts/missions/rewards.mfk",
                             "RAW_HIGH" },
                ArchiveFile{ "CustomFiles/scripts/missions/e3rwrds.mfk",
                             "E3_HIGH" } } );

        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot( std::vector< ModContent >{ low, high } );
        snapshot->SetGeneratedFile( "scripts/missions/rewards.mfk",
                                    "COMPOSED", "RewardsComposer" );
        snapshot->SuppressPath( "scripts/missions/e3rwrds.mfk" );

        const std::vector< VfsFile > filesBefore = snapshot->GetFiles();
        const std::vector< VfsConflict > conflictsBefore =
            snapshot->GetConflicts();
        const std::vector< ModContent > contentsBefore =
            snapshot->GetContents();
        VfsFile rewardBefore = VfsFile();
        VfsFile sharedBefore = VfsFile();
        VfsFile suppressedBefore = VfsFile();
        CHECK( snapshot->Resolve( "scripts/missions/rewards.mfk",
                                  rewardBefore ) );
        CHECK( snapshot->Resolve( "art/shared.p3d", sharedBefore ) );
        CHECK( !snapshot->Resolve( "scripts/missions/e3rwrds.mfk",
                                   suppressedBefore ) );

        JointCompatibilityInput firstInput;
        firstInput.snapshot = snapshot;
        firstInput.installedMods = {
            MakeJointTestInput( "high.lmlm", true, true ),
            MakeJointTestInput( "low.lmlm", true, true )
        };
        JointCompatibilityInput reversedInput = firstInput;
        std::reverse( reversedInput.installedMods.begin(),
                      reversedInput.installedMods.end() );

        const JointCompatibilityEvaluator evaluator(
            HackRegistry::GetInstance() );
        const JointCompatibilityReport first = evaluator.Evaluate( firstInput );
        const JointCompatibilityReport repeated =
            evaluator.Evaluate( firstInput );
        const JointCompatibilityReport reversed =
            evaluator.Evaluate( reversedInput );

        CHECK( SameJointTestReport( first, repeated ) );
        CHECK( SameJointTestReport( first, reversed ) );
        CHECK( first.snapshot.get() == snapshot.get() );
        CHECK( reversed.snapshot.get() == snapshot.get() );

        const JointCollision* rewardCollision = FindJointTestCollision(
            first, JointCollisionSurface::VfsMountedPath,
            "scripts/missions/rewards.mfk" );
        CHECK( rewardCollision != NULL );
        if( rewardCollision != NULL )
        {
            CHECK( rewardCollision->classification ==
                   JointCollisionClass::Mergeable );
            CHECK( rewardCollision->reason ==
                   JointCollisionReason::ComposedRewardScript );
            CHECK( rewardCollision->resolution ==
                   JointResolutionOutcome::Composed );
        }
        const JointCollision* e3Collision = FindJointTestCollision( first,
            JointCollisionSurface::VfsMountedPath,
            "scripts/missions/e3rwrds.mfk" );
        CHECK( e3Collision != NULL );
        if( e3Collision != NULL )
        {
            CHECK( e3Collision->classification ==
                   JointCollisionClass::PotentialIncompatibility );
            CHECK( e3Collision->reason ==
                   JointCollisionReason::RewardCompositionNotPublished );
            CHECK( e3Collision->resolution ==
                   JointResolutionOutcome::Suppressed );
        }

        // Snapshot routes, winners, conflicts, candidates, priorities and
        // Resolve() outcomes are identical before and after evaluation.
        const std::vector< VfsFile > filesAfter = snapshot->GetFiles();
        const std::vector< VfsConflict > conflictsAfter =
            snapshot->GetConflicts();
        const std::vector< ModContent > contentsAfter =
            snapshot->GetContents();
        CHECK_EQ( static_cast< unsigned int >( filesAfter.size() ),
                  static_cast< unsigned int >( filesBefore.size() ) );
        if( filesAfter.size() == filesBefore.size() )
        {
            for( std::size_t i = 0; i < filesAfter.size(); ++i )
            {
                CHECK( SameJointTestVfsFile( filesAfter[ i ],
                                             filesBefore[ i ] ) );
            }
        }
        CHECK_EQ( static_cast< unsigned int >( conflictsAfter.size() ),
                  static_cast< unsigned int >( conflictsBefore.size() ) );
        if( conflictsAfter.size() == conflictsBefore.size() )
        {
            for( std::size_t i = 0; i < conflictsAfter.size(); ++i )
            {
                CHECK_EQ( conflictsAfter[ i ].path,
                          conflictsBefore[ i ].path );
                CHECK_EQ( static_cast< unsigned int >(
                              conflictsAfter[ i ].candidates.size() ),
                          static_cast< unsigned int >(
                              conflictsBefore[ i ].candidates.size() ) );
                if( conflictsAfter[ i ].candidates.size() ==
                    conflictsBefore[ i ].candidates.size() )
                {
                    for( std::size_t c = 0;
                         c < conflictsAfter[ i ].candidates.size(); ++c )
                    {
                        CHECK( SameJointTestVfsFile(
                            conflictsAfter[ i ].candidates[ c ],
                            conflictsBefore[ i ].candidates[ c ] ) );
                    }
                }
            }
        }
        CHECK_EQ( static_cast< unsigned int >( contentsAfter.size() ),
                  static_cast< unsigned int >( contentsBefore.size() ) );
        if( contentsAfter.size() == contentsBefore.size() )
        {
            for( std::size_t i = 0; i < contentsAfter.size(); ++i )
            {
                CHECK_EQ( contentsAfter[ i ].modFileName,
                          contentsBefore[ i ].modFileName );
                CHECK_EQ( static_cast< unsigned int >(
                              contentsAfter[ i ].findings.size() ),
                          static_cast< unsigned int >(
                              contentsBefore[ i ].findings.size() ) );
                if( contentsAfter[ i ].findings.size() ==
                    contentsBefore[ i ].findings.size() )
                {
                    for( std::size_t f = 0;
                         f < contentsAfter[ i ].findings.size(); ++f )
                    {
                        CHECK( contentsAfter[ i ].findings[ f ].code ==
                               contentsBefore[ i ].findings[ f ].code );
                        CHECK_EQ( contentsAfter[ i ].findings[ f ].path,
                                  contentsBefore[ i ].findings[ f ].path );
                        CHECK_EQ( contentsAfter[ i ].findings[ f ].message,
                                  contentsBefore[ i ].findings[ f ].message );
                    }
                }
            }
        }

        VfsFile rewardAfter = VfsFile();
        VfsFile sharedAfter = VfsFile();
        VfsFile suppressedAfter = VfsFile();
        CHECK( snapshot->Resolve( "scripts/missions/rewards.mfk",
                                  rewardAfter ) );
        CHECK( SameJointTestVfsFile( rewardBefore, rewardAfter ) );
        CHECK( rewardAfter.generated );
        CHECK( snapshot->Resolve( "art/shared.p3d", sharedAfter ) );
        CHECK( SameJointTestVfsFile( sharedBefore, sharedAfter ) );
        CHECK_EQ( sharedAfter.modFileName, std::string( "high.lmlm" ) );
        CHECK( !snapshot->Resolve( "scripts/missions/e3rwrds.mfk",
                                   suppressedAfter ) );
        CHECK( !suppressedAfter.generated );

        RemoveTree( dir );
    }

    class FakeJointSnapshotSource
        : public MobileModLoader::IJointSnapshotSource
    {
    public:
        FakeJointSnapshotSource()
            : revision( 0 ), inProgress( false ), resultReady( false ),
              nextResult( MobileModLoader::RefreshResult::Published ),
              beginCalls( 0 ), pollCalls( 0 ), nextGeneration( 0 ),
              activeGeneration( 0 )
        {
        }

        virtual unsigned long long BeginRefresh(
            MobileModLoader::ModManager& )
        {
            ++beginCalls;
            activeGeneration = ++nextGeneration;
            inProgress = true;
            resultReady = false;
            return activeGeneration;
        }

        virtual bool PollRefresh( unsigned long long generation,
                                  MobileModLoader::RefreshResult& result )
        {
            ++pollCalls;
            if( generation != activeGeneration || !resultReady )
            {
                return false;
            }
            result = nextResult;
            resultReady = false;
            return true;
        }

        virtual bool IsRefreshInProgress() const
        {
            return inProgress;
        }

        virtual MobileModLoader::PublishedSnapshotState
        GetPublishedSnapshotState() const
        {
            MobileModLoader::PublishedSnapshotState state;
            state.snapshot = published;
            state.contentRevision = revision;
            return state;
        }

        virtual std::string GetLastBuildError() const
        {
            return lastError;
        }

        void Complete(
            MobileModLoader::RefreshResult result,
            const std::shared_ptr< const MobileModLoader::VfsSnapshot >&
                snapshot,
            unsigned long long newRevision,
            const std::string& error = std::string() )
        {
            resultReady = true;
            nextResult = result;
            inProgress = false;
            if( result == MobileModLoader::RefreshResult::Published )
            {
                published = snapshot;
                revision = newRevision;
                lastError.clear();
            }
            else if( result ==
                     MobileModLoader::RefreshResult::BuildFailed )
            {
                lastError = error;
            }
        }

        void PublishExternally(
            const std::shared_ptr< const MobileModLoader::VfsSnapshot >&
                snapshot,
            unsigned long long newRevision )
        {
            published = snapshot;
            revision = newRevision;
            lastError.clear();
            inProgress = false;
            resultReady = false;
        }

        std::shared_ptr< const MobileModLoader::VfsSnapshot > published;
        unsigned long long revision;
        bool inProgress;
        bool resultReady;
        MobileModLoader::RefreshResult nextResult;
        std::string lastError;
        int beginCalls;
        int pollCalls;
        unsigned long long nextGeneration;
        unsigned long long activeGeneration;
    };

    bool JointTestCollisionWinnerIs(
        const MobileModLoader::JointCompatibilityReport& report,
        const std::string& fileName )
    {
        const MobileModLoader::JointCollision* collision =
            FindJointTestCollision(
                report, MobileModLoader::JointCollisionSurface::VfsMountedPath,
                "art/shared.p3d" );
        if( collision == NULL ||
            collision->classification !=
                MobileModLoader::JointCollisionClass::Undetermined )
        {
            return false;
        }
        for( std::size_t p = 0; p < collision->participants.size(); ++p )
        {
            if( collision->participants[ p ].role ==
                    MobileModLoader::JointParticipantRole::Winner &&
                collision->participants[ p ].modFileName == fileName )
            {
                return true;
            }
        }
        return false;
    }

    void TestJointCompatibilityControllerLifecycle()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent contentA = LoadJointTestContent(
            dir, "a.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=A\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "A" },
                ArchiveFile{ "CustomFiles/art/a_only.p3d", "A_ONLY" } } );
        const ModContent contentB = LoadJointTestContent(
            dir, "b.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=B\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "B" },
                ArchiveFile{ "CustomFiles/art/b_only.p3d", "B_ONLY" } } );
        CHECK( WriteFile( dir + "/bad.lmlm", "not an LSPA archive" ) );

        const std::shared_ptr< VfsSnapshot > snapshotA =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );
        const std::shared_ptr< VfsSnapshot > snapshotB =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ contentA, contentB } );
        const std::shared_ptr< VfsSnapshot > snapshotBFirst =
            BuildJointTestSnapshot(
                std::vector< ModContent >{ contentB, contentA } );
        const std::shared_ptr< VfsSnapshot > snapshotOnlyB =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentB } );

        ModManager& manager = ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );

        FakeJointSnapshotSource source;
        source.published = snapshotA;
        source.revision = 1;
        source.inProgress = true;
        JointCompatibilityController controller( manager, source );

        // While the snapshot is being built the controller exposes no report
        // and never evaluates.
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( !controller.HasCurrentReport() );
        CHECK( controller.GetCurrentReport() == NULL );
        CHECK_EQ( controller.GetEvaluationCount(), 0ULL );
        for( int i = 0; i < 4; ++i )
        {
            controller.Poll();
        }
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( controller.GetCurrentReport() == NULL );
        CHECK_EQ( controller.GetEvaluationCount(), 0ULL );

        // Published snapshot + matching inventory -> Ready, one evaluation.
        source.inProgress = false;
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK( controller.HasCurrentReport() );
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK_EQ( controller.GetReportRevision(), 1ULL );
        const JointCompatibilityReport* report =
            controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report == NULL )
        {
            RemoveTree( dir );
            return;
        }
        CHECK( report->snapshot.get() == snapshotA.get() );
        CHECK( report->consistency.empty() );
        CHECK_EQ( static_cast< unsigned int >( report->mods.size() ), 3u );
        const std::size_t aIndex =
            FindJointTestAssessment( *report, "a.lmlm" );
        const std::size_t bIndex =
            FindJointTestAssessment( *report, "b.lmlm" );
        const std::size_t badIndex =
            FindJointTestAssessment( *report, "bad.lmlm" );
        CHECK( aIndex != kJointNoIndex );
        CHECK( bIndex != kJointNoIndex );
        CHECK( badIndex != kJointNoIndex );
        if( aIndex != kJointNoIndex && bIndex != kJointNoIndex &&
            badIndex != kJointNoIndex )
        {
            CHECK( report->mods[ aIndex ].state ==
                   JointModState::ValidEnabled );
            CHECK( report->mods[ aIndex ].inSnapshot );
            CHECK( report->mods[ bIndex ].state ==
                   JointModState::ValidDisabled );
            CHECK( !report->mods[ bIndex ].inSnapshot );
            CHECK( report->mods[ badIndex ].state ==
                   JointModState::Invalid );
            CHECK( !report->mods[ badIndex ].inSnapshot );
        }

        // Steady state Polls never re-evaluate.
        for( int i = 0; i < 5; ++i )
        {
            controller.Poll();
        }
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK_EQ( controller.GetReportRevision(), 1ULL );

        // Enabling a mod starts one refresh and keeps the old report hidden
        // until the new snapshot is accepted.
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 1 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( !controller.HasCurrentReport() );
        CHECK( controller.GetCurrentReport() == NULL );
        controller.Poll();
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        source.Complete( RefreshResult::Published, snapshotB, 2 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 2ULL );
        CHECK_EQ( controller.GetReportRevision(), 2ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotB.get() );
            CHECK( report->consistency.empty() );
            CHECK( JointTestCollisionWinnerIs( *report, "b.lmlm" ) );
        }

        // Effective order change re-evaluates and changes the winner.
        CHECK( manager.SetLoadOrder(
            std::vector< std::string >{ "b.lmlm", "a.lmlm" } ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 2 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( controller.GetCurrentReport() == NULL );
        source.Complete( RefreshResult::Published, snapshotBFirst, 3 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        CHECK_EQ( controller.GetReportRevision(), 3ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotBFirst.get() );
            CHECK( JointTestCollisionWinnerIs( *report, "a.lmlm" ) );
        }

        // Stale result is discarded and retried without evaluating.
        CHECK( manager.SetModEnabled( "a.lmlm", false ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 3 );
        source.Complete( RefreshResult::Stale,
                         std::shared_ptr< const VfsSnapshot >(), 0 );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 4 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( controller.GetCurrentReport() == NULL );
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        source.Complete( RefreshResult::Published, snapshotOnlyB, 4 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 4ULL );
        CHECK_EQ( controller.GetReportRevision(), 4ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotOnlyB.get() );
            CHECK( report->consistency.empty() );
            CHECK( report->collisions.empty() );
        }

        // Inventory/order changes while a build is pending supersede it: the
        // old generation never gets paired with the new inventory.
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 5 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( manager.SetLoadOrder(
            std::vector< std::string >{ "a.lmlm", "b.lmlm" } ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 6 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( controller.GetCurrentReport() == NULL );
        CHECK_EQ( controller.GetEvaluationCount(), 4ULL );
        source.Complete( RefreshResult::Published, snapshotB, 5 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 5ULL );
        CHECK_EQ( controller.GetReportRevision(), 5ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotB.get() );
            CHECK( JointTestCollisionWinnerIs( *report, "b.lmlm" ) );
        }

        // BuildFailed evaluates with no snapshot (Degraded), never exposing
        // the previously published snapshot as the current one.
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 7 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        source.Complete( RefreshResult::BuildFailed,
                         std::shared_ptr< const VfsSnapshot >(), 0,
                         "fallo simulado" );
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );
        CHECK( controller.HasCurrentReport() );
        CHECK_EQ( controller.GetEvaluationCount(), 6ULL );
        CHECK_EQ( controller.GetReportRevision(), 6ULL );
        CHECK_EQ( controller.GetLastError(), std::string( "fallo simulado" ) );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == NULL );
            CHECK( report->consistency.empty() );
            CHECK( report->collisions.empty() );
        }
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );
        CHECK_EQ( controller.GetEvaluationCount(), 6ULL );

        // Recovery through a publication not initiated by the controller.
        const std::shared_ptr< VfsSnapshot > snapshotAExternal =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );
        source.PublishExternally( snapshotAExternal, 6 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 7ULL );
        CHECK_EQ( controller.GetReportRevision(), 7ULL );
        CHECK( controller.GetLastError().empty() );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotAExternal.get() );
        }

        // External refresh in progress is observed as Updating and its
        // published result is accepted without the controller starting it.
        source.inProgress = true;
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( controller.GetCurrentReport() == NULL );
        CHECK_EQ( controller.GetEvaluationCount(), 7ULL );
        const std::shared_ptr< VfsSnapshot > snapshotAExternal2 =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );
        source.PublishExternally( snapshotAExternal2, 7 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 8ULL );
        CHECK_EQ( controller.GetReportRevision(), 8ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotAExternal2.get() );
        }

        // Steady-state external publication while Ready is detected too.
        const std::shared_ptr< VfsSnapshot > snapshotAExternal3 =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );
        source.PublishExternally( snapshotAExternal3, 8 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 9ULL );
        CHECK_EQ( controller.GetReportRevision(), 9ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotAExternal3.get() );
        }
        for( int i = 0; i < 4; ++i )
        {
            controller.Poll();
        }
        CHECK_EQ( controller.GetEvaluationCount(), 9ULL );
        CHECK_EQ( controller.GetReportRevision(), 9ULL );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestJointCompatibilityControllerEdgeStates()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent contentA = LoadJointTestContent(
            dir, "a.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=A\n" },
                ArchiveFile{ "CustomFiles/art/a_only.p3d", "A_ONLY" } } );
        const std::shared_ptr< VfsSnapshot > snapshotA =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );
        const std::shared_ptr< VfsSnapshot > snapshotA2 =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );

        ModManager& manager = ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );

        // No snapshot and no build in progress: degraded, with no invented
        // snapshot, and steady polling does not evaluate again.
        FakeJointSnapshotSource source;
        source.published.reset();
        source.revision = 0;
        source.inProgress = false;
        JointCompatibilityController controller( manager, source );
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );
        CHECK( controller.HasCurrentReport() );
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK_EQ( controller.GetReportRevision(), 1ULL );
        const JointCompatibilityReport* report =
            controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == NULL );
            CHECK( report->consistency.empty() );
        }
        CHECK( !controller.GetLastError().empty() );
        controller.Poll();
        controller.Poll();
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );

        // External publication recovers without a controller-started build.
        source.PublishExternally( snapshotA, 1 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 2ULL );
        CHECK_EQ( controller.GetReportRevision(), 2ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotA.get() );
        }

        // An external build may fail between two Polls without exposing an
        // in-progress state. The previous snapshot must not stay current.
        source.lastError = "fallo externo instantaneo";
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        CHECK_EQ( controller.GetReportRevision(), 3ULL );
        CHECK_EQ( controller.GetLastError(),
                  std::string( "fallo externo instantaneo" ) );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == NULL );
        }
        controller.Poll();
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Degraded );
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );

        // Recovery with a new external publication.
        source.PublishExternally( snapshotA2, 2 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 4ULL );
        CHECK_EQ( controller.GetReportRevision(), 4ULL );
        CHECK( controller.GetLastError().empty() );

        // A rescan that adds only an invalid mod changes the inventory
        // signature. The registry may report Unchanged for the same enabled
        // inputs, yet the new Invalid assessment must still be evaluated.
        CHECK( WriteFile( dir + "/bad.lmlm", "not an LSPA archive" ) );
        CHECK( manager.Refresh() );
        CHECK_EQ( static_cast< unsigned int >(
                      manager.GetInvalidModCount() ), 1u );
        controller.Poll();
        CHECK_EQ( source.beginCalls, 1 );
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( !controller.HasCurrentReport() );
        CHECK( controller.GetCurrentReport() == NULL );
        source.Complete( RefreshResult::Unchanged,
                         std::shared_ptr< const VfsSnapshot >(), 0 );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 5ULL );
        CHECK_EQ( controller.GetReportRevision(), 5ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == snapshotA2.get() );
            const std::size_t badIndex =
                FindJointTestAssessment( *report, "bad.lmlm" );
            CHECK( badIndex != kJointNoIndex );
            if( badIndex != kJointNoIndex )
            {
                CHECK( report->mods[ badIndex ].state ==
                       JointModState::Invalid );
                CHECK( !report->mods[ badIndex ].inSnapshot );
            }
        }
        controller.Poll();
        CHECK_EQ( controller.GetEvaluationCount(), 5ULL );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestJointCompatibilityControllerWithRegistry()
    {
        using namespace MobileModLoader;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent contentA = LoadJointTestContent(
            dir, "a.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=A\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "A" },
                ArchiveFile{ "CustomFiles/art/a_only.p3d", "A_ONLY" } } );
        const ModContent contentB = LoadJointTestContent(
            dir, "b.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=B\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "B" },
                ArchiveFile{ "CustomFiles/art/b_only.p3d", "B_ONLY" } } );
        (void)contentA;
        (void)contentB;
        CHECK( WriteFile( dir + "/bad.lmlm", "not an LSPA archive" ) );

        ModManager& manager = ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK_EQ( static_cast< unsigned int >(
                      manager.GetInvalidModCount() ), 1u );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b.lmlm", false ) );

        ModContentRegistry& registry = ModContentRegistry::GetInstance();
        CHECK( registry.RefreshIfNeeded( manager ) ==
               RefreshResult::Published );
        const PublishedSnapshotState initialState =
            registry.GetPublishedSnapshotState();
        CHECK( initialState.snapshot.get() != NULL );
        CHECK( initialState.contentRevision > 0 );
        CHECK( !registry.IsRefreshInProgress() );

        ModContentRegistrySnapshotSource source( registry );
        JointCompatibilityController controller( manager, source );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK_EQ( controller.GetReportRevision(), 1ULL );
        const std::shared_ptr< const VfsSnapshot > firstSnapshot =
            registry.GetSnapshot();
        CHECK( firstSnapshot.get() == initialState.snapshot.get() );
        const JointCompatibilityReport* report =
            controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == firstSnapshot.get() );
            CHECK( report->consistency.empty() );
            CHECK_EQ( static_cast< unsigned int >(
                          report->mods.size() ), 3u );
            CHECK_EQ( static_cast< unsigned int >(
                          report->snapshot->GetContents().size() ), 1u );
            const std::size_t badIndex =
                FindJointTestAssessment( *report, "bad.lmlm" );
            CHECK( badIndex != kJointNoIndex );
            if( badIndex != kJointNoIndex )
            {
                CHECK( report->mods[ badIndex ].state ==
                       JointModState::Invalid );
                CHECK( !report->mods[ badIndex ].inSnapshot );
            }
        }
        controller.Poll();
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );

        // Enabling a mod drives the real asynchronous registry through the
        // controller: one evaluation per accepted update.
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        CHECK( !controller.HasCurrentReport() );
        CHECK( controller.GetCurrentReport() == NULL );
        for( int i = 0;
             i < 5000 &&
             controller.GetState() == JointCompatibilityState::Updating;
             ++i )
        {
            controller.Poll();
            if( controller.GetState() == JointCompatibilityState::Updating )
            {
                std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
            }
        }
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 2ULL );
        CHECK_EQ( controller.GetReportRevision(), 2ULL );
        const std::shared_ptr< const VfsSnapshot > secondSnapshot =
            registry.GetSnapshot();
        CHECK( secondSnapshot.get() != NULL );
        CHECK( firstSnapshot->GetContents().size() ==
               static_cast< std::size_t >( 1 ) );
        VfsFile oldFile;
        CHECK( firstSnapshot->Resolve( "art/shared.p3d", oldFile ) );
        CHECK_EQ( oldFile.modFileName, std::string( "a.lmlm" ) );
        VfsFileHandle handle;
        std::string error;
        CHECK( VfsSnapshot::Open( firstSnapshot, "art/a_only.p3d", handle,
                                  error ) );
        std::vector< unsigned char > data;
        CHECK( handle.Read( data, error ) );
        CHECK_EQ( std::string( data.begin(), data.end() ),
                  std::string( "A_ONLY" ) );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == secondSnapshot.get() );
            CHECK( report->consistency.empty() );
            CHECK_EQ( static_cast< unsigned int >(
                          report->snapshot->GetContents().size() ), 2u );
            CHECK( JointTestCollisionWinnerIs( *report, "b.lmlm" ) );
        }
        const PublishedSnapshotState secondState =
            registry.GetPublishedSnapshotState();
        CHECK( secondState.snapshot.get() == secondSnapshot.get() );
        CHECK( secondState.contentRevision > initialState.contentRevision );
        CHECK( !registry.IsRefreshInProgress() );
        ModSettings persisted;
        CHECK( persisted.Load( dir + "/ModLoader.ini" ) );
        CHECK( persisted.IsEnabled( "a.lmlm" ) );
        CHECK( persisted.IsEnabled( "b.lmlm" ) );

        // Load order changes the winning participant while preserving the
        // previously published snapshot and its files.
        CHECK( manager.SetLoadOrder(
            std::vector< std::string >{ "b.lmlm", "a.lmlm" } ) );
        controller.Poll();
        CHECK( controller.GetState() ==
               JointCompatibilityState::Updating );
        for( int i = 0;
             i < 5000 &&
             controller.GetState() == JointCompatibilityState::Updating;
             ++i )
        {
            controller.Poll();
            if( controller.GetState() == JointCompatibilityState::Updating )
            {
                std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
            }
        }
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        CHECK_EQ( controller.GetReportRevision(), 3ULL );
        ModSettings persistedOrder;
        CHECK( persistedOrder.Load( dir + "/ModLoader.ini" ) );
        const std::vector< std::string >& savedOrder =
            persistedOrder.GetLoadOrder();
        CHECK_EQ( static_cast< unsigned int >( savedOrder.size() ), 2u );
        if( savedOrder.size() == 2 )
        {
            CHECK_EQ( PathUtils::ToLowerAscii( savedOrder[ 0 ] ),
                      std::string( "b.lmlm" ) );
            CHECK_EQ( PathUtils::ToLowerAscii( savedOrder[ 1 ] ),
                      std::string( "a.lmlm" ) );
        }
        const std::shared_ptr< const VfsSnapshot > thirdSnapshot =
            registry.GetSnapshot();
        CHECK( thirdSnapshot.get() != NULL );
        CHECK( thirdSnapshot.get() != secondSnapshot.get() );
        VfsFile winner;
        CHECK( thirdSnapshot->Resolve( "art/shared.p3d", winner ) );
        CHECK_EQ( winner.modFileName, std::string( "a.lmlm" ) );
        CHECK( secondSnapshot->Resolve( "art/shared.p3d", oldFile ) );
        CHECK_EQ( oldFile.modFileName, std::string( "b.lmlm" ) );
        CHECK_EQ( static_cast< unsigned int >(
                      secondSnapshot->GetContents().size() ), 2u );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            CHECK( report->snapshot.get() == thirdSnapshot.get() );
            CHECK( JointTestCollisionWinnerIs( *report, "a.lmlm" ) );
        }
        controller.Poll();
        controller.Poll();
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        CHECK_EQ( controller.GetReportRevision(), 3ULL );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        RemoveTree( dir );
    }

    void TestCompatibilityViewModelHeadless()
    {
        using namespace MobileModLoader;
        using namespace MobileModLoader::Ui;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }

        const ModContent low = LoadJointTestContent(
            dir, "low.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=Low\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "LOW" },
                ArchiveFile{ "Unknown/low.txt", "unknown" } } );
        const ModContent high = LoadJointTestContent(
            dir, "high.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=High\n" },
                ArchiveFile{ "CustomFiles/art/shared.p3d", "HIGH" } } );
        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot( std::vector< ModContent >{ low, high } );

        CompatibilityInputMod lowInput =
            MakeJointTestInput( "low.lmlm", true, true );
        AddJointTestDeclaration( lowInput,
            ModDeclarationKind::RequiredMod, "missing.lmlm" );
        CompatibilityInputMod highInput =
            MakeJointTestInput( "high.lmlm", true, true );
        CompatibilityInputMod disabledInput =
            MakeJointTestInput( "disabled.lmlm", false, true );
        CompatibilityInputMod invalidInput =
            MakeJointTestInput( "invalid.lmlm", true, false );

        JointCompatibilityInput input;
        input.snapshot = snapshot;
        input.installedMods = { lowInput, highInput, disabledInput,
                                invalidInput };
        const JointCompatibilityEvaluator evaluator(
            HackRegistry::GetInstance() );
        const JointCompatibilityReport report = evaluator.Evaluate( input );

        CompatibilityViewModel view;
        CHECK( !view.HasReport() );
        view.SetReport( &report );
        CHECK( view.HasReport() );
        CHECK( view.GetReport() == &report );

        const CompatibilitySummary& summary = view.GetSummary();
        CHECK_EQ( static_cast< unsigned int >( summary.collisions ),
                  static_cast< unsigned int >( report.collisions.size() ) );
        CHECK_EQ( static_cast< unsigned int >( summary.consistency ),
                  static_cast< unsigned int >( report.consistency.size() ) );
        CHECK( summary.diagnostics > 0 );
        CHECK( summary.errors > 0 );

        const std::size_t lowAssessment =
            FindJointTestAssessment( report, "low.lmlm" );
        CHECK( lowAssessment != kJointNoIndex );
        const std::size_t lowCompatibilityIndex =
            lowAssessment != kJointNoIndex
                ? report.mods[ lowAssessment ].compatibilityModIndex
                : kJointNoIndex;
        const std::size_t lowContentIndex =
            lowAssessment != kJointNoIndex
                ? report.mods[ lowAssessment ].contentIndex
                : kJointNoIndex;

        bool seenHeader = false;
        bool seenDiagnostic = false;
        bool seenCollision = false;
        bool seenParticipant = false;
        bool seenFinding = false;
        const std::vector< CompatibilityRow >& globalRows =
            view.GetGlobalRows();
        for( std::size_t i = 0; i < globalRows.size(); ++i )
        {
            const CompatibilityRow& row = globalRows[ i ];
            if( row.kind == CompatibilityRowKind::Header )
            {
                seenHeader = true;
                CHECK( !view.GetRowTitle( row ).empty() );
                continue;
            }
            if( row.kind == CompatibilityRowKind::Diagnostic )
            {
                seenDiagnostic = true;
                CHECK( row.compatibilityModIndex <
                       report.compatibility.mods.size() );
                CHECK( row.diagnosticIndex <
                       report.compatibility.mods[
                           row.compatibilityModIndex ].diagnostics.size() );
                if( row.compatibilityModIndex <
                        report.compatibility.mods.size() &&
                    row.diagnosticIndex <
                        report.compatibility.mods[
                            row.compatibilityModIndex ]
                            .diagnostics.size() )
                {
                    const CompatibilityDiagnostic& diagnostic =
                        report.compatibility.mods[
                            row.compatibilityModIndex ].diagnostics[
                                row.diagnosticIndex ];
                    if( !diagnostic.message.empty() )
                    {
                        CHECK( view.GetRowDetail( row ).find(
                                   diagnostic.message ) !=
                               std::string::npos );
                    }
                    const CompatibilityTone expected =
                        diagnostic.severity == DiagnosticSeverity::Error
                            ? CompatibilityTone::Error
                            : ( diagnostic.severity ==
                                    DiagnosticSeverity::Warning
                                    ? CompatibilityTone::Warning
                                    : CompatibilityTone::Info );
                    CHECK( row.tone == expected );
                }
            }
            else if( row.kind == CompatibilityRowKind::Collision )
            {
                seenCollision = true;
                CHECK( row.collisionIndex < report.collisions.size() );
                if( row.collisionIndex < report.collisions.size() )
                {
                    const JointCollision& collision =
                        report.collisions[ row.collisionIndex ];
                    CHECK( view.GetRowTitle( row ).find( collision.path ) !=
                           std::string::npos );
                    if( !collision.rationale.empty() )
                    {
                        CHECK( view.GetRowDetail( row ).find(
                                   collision.rationale ) !=
                               std::string::npos );
                    }
                    const CompatibilityTone expectedTone =
                        collision.classification ==
                                JointCollisionClass::Coexisting
                            ? CompatibilityTone::Coexisting
                            : ( collision.classification ==
                                        JointCollisionClass::Mergeable
                                    ? CompatibilityTone::Mergeable
                                    : ( collision.classification ==
                                                JointCollisionClass::PriorityReplacement
                                            ? CompatibilityTone::Replacement
                                            : ( collision.classification ==
                                                        JointCollisionClass::Undetermined
                                                    ? CompatibilityTone::Undetermined
                                                    : ( collision.severity ==
                                                                DiagnosticSeverity::Error
                                                            ? CompatibilityTone::Error
                                                            : CompatibilityTone::Warning ) ) ) );
                    CHECK( row.tone == expectedTone );
                }
            }
            else if( row.kind == CompatibilityRowKind::Participant )
            {
                seenParticipant = true;
                CHECK( row.collisionIndex < report.collisions.size() );
                if( row.collisionIndex < report.collisions.size() )
                {
                    const JointCollision& collision =
                        report.collisions[ row.collisionIndex ];
                    CHECK( row.participantIndex <
                           collision.participants.size() );
                    if( row.participantIndex <
                        collision.participants.size() )
                    {
                        const JointParticipant& participant =
                            collision.participants[ row.participantIndex ];
                        CHECK( view.GetRowTitle( row ).find(
                                   participant.modFileName ) !=
                               std::string::npos );
                        CHECK( view.GetRowDetail( row ).find(
                                   CompatibilityViewModel::RoleText(
                                       participant.role ) ) !=
                               std::string::npos );
                    }
                }
            }
            else if( row.kind == CompatibilityRowKind::ContentFinding )
            {
                seenFinding = true;
                CHECK( report.snapshot.get() != NULL );
                CHECK( row.contentIndex <
                       report.snapshot->GetContents().size() );
                if( report.snapshot.get() != NULL &&
                    row.contentIndex <
                        report.snapshot->GetContents().size() )
                {
                    const ModContent& content =
                        report.snapshot->GetContents()[ row.contentIndex ];
                    CHECK( row.findingIndex < content.findings.size() );
                    if( row.findingIndex < content.findings.size() )
                    {
                        CHECK( view.GetRowDetail( row ).find(
                                   content.findings[ row.findingIndex ].message ) !=
                               std::string::npos );
                    }
                }
            }
        }
        CHECK( seenHeader );
        CHECK( seenDiagnostic );
        CHECK( seenCollision );
        CHECK( seenParticipant );
        CHECK( seenFinding );

        // Per-mod sheet reuses the same indices as the report.
        CHECK( view.BuildModDetail( "low.lmlm" ) );
        bool detailDiagnostic = false;
        bool detailCollision = false;
        bool detailFinding = false;
        const std::vector< CompatibilityRow >& detailRows =
            view.GetModDetailRows();
        for( std::size_t i = 0; i < detailRows.size(); ++i )
        {
            const CompatibilityRow& row = detailRows[ i ];
            if( row.kind == CompatibilityRowKind::Diagnostic )
            {
                detailDiagnostic = true;
                CHECK_EQ( row.compatibilityModIndex,
                          lowCompatibilityIndex );
                CHECK( row.compatibilityModIndex <
                       report.compatibility.mods.size() );
                CHECK( row.diagnosticIndex <
                       report.compatibility.mods[
                           row.compatibilityModIndex ].diagnostics.size() );
            }
            else if( row.kind == CompatibilityRowKind::Collision )
            {
                detailCollision = true;
                CHECK( row.collisionIndex < report.collisions.size() );
                if( row.collisionIndex < report.collisions.size() )
                {
                    bool involvesLow = false;
                    const JointCollision& collision =
                        report.collisions[ row.collisionIndex ];
                    for( std::size_t p = 0;
                         p < collision.participants.size(); ++p )
                    {
                        if( collision.participants[ p ].modIndex ==
                            lowAssessment )
                        {
                            involvesLow = true;
                        }
                    }
                    CHECK( involvesLow );
                }
            }
            else if( row.kind == CompatibilityRowKind::ContentFinding )
            {
                detailFinding = true;
                CHECK_EQ( row.contentIndex, lowContentIndex );
                CHECK( report.snapshot.get() != NULL );
                if( report.snapshot.get() != NULL &&
                    row.contentIndex <
                        report.snapshot->GetContents().size() )
                {
                    CHECK( row.findingIndex <
                           report.snapshot->GetContents()[
                               row.contentIndex ].findings.size() );
                }
            }
        }
        CHECK( detailDiagnostic );
        CHECK( detailCollision );
        CHECK( detailFinding );

        const CompatibilityModStatus lowStatus =
            view.GetModStatus( "low.lmlm" );
        CHECK( lowStatus.known );
        CHECK( !lowStatus.ambiguousIdentity );
        CHECK( lowStatus.issueCount > 0 );
        CHECK( lowStatus.tone == CompatibilityTone::Error );
        CHECK( !lowStatus.badge.empty() );
        const CompatibilityModStatus disabledStatus =
            view.GetModStatus( "disabled.lmlm" );
        CHECK( disabledStatus.known );
        CHECK( disabledStatus.tone == CompatibilityTone::Neutral );
        CHECK_EQ( disabledStatus.badge, std::string( "OFF" ) );
        const CompatibilityModStatus invalidStatus =
            view.GetModStatus( "invalid.lmlm" );
        CHECK( invalidStatus.known );
        CHECK( invalidStatus.tone == CompatibilityTone::Error );
        CHECK( invalidStatus.issueCount > 0 );
        CHECK_EQ( invalidStatus.badge, std::string( "INV" ) );
        CHECK( !view.GetModStatus( "missing.lmlm" ).known );
        CHECK( !view.BuildModDetail( "missing.lmlm" ) );
        CHECK( view.GetModDetailRows().empty() );

        // Duplicate identities are reported without guessing which mod the
        // card belongs to.
        JointCompatibilityInput duplicateInput;
        duplicateInput.installedMods = {
            MakeJointTestInput( "dup.lmlm", true, true ),
            MakeJointTestInput( "dup.lmlm", true, true ) };
        const JointCompatibilityReport duplicateReport =
            evaluator.Evaluate( duplicateInput );
        CHECK( !duplicateReport.consistency.empty() );
        view.SetReport( &duplicateReport );
        const CompatibilityModStatus duplicateStatus =
            view.GetModStatus( "dup.lmlm" );
        CHECK( duplicateStatus.known );
        CHECK( duplicateStatus.ambiguousIdentity );
        CHECK_EQ( duplicateStatus.badge, std::string( "DUP" ) );
        CHECK( !view.BuildModDetail( "dup.lmlm" ) );
        CHECK( view.GetModDetailRows().empty() );
        bool duplicateConsistencyRow = false;
        bool duplicateSuppressNotice = false;
        const std::vector< CompatibilityRow >& duplicateRows =
            view.GetGlobalRows();
        for( std::size_t i = 0; i < duplicateRows.size(); ++i )
        {
            const CompatibilityRow& row = duplicateRows[ i ];
            if( row.kind == CompatibilityRowKind::Consistency )
            {
                duplicateConsistencyRow = true;
                CHECK( row.consistencyIndex <
                       duplicateReport.consistency.size() );
                if( row.consistencyIndex <
                    duplicateReport.consistency.size() )
                {
                    CHECK( view.GetRowDetail( row ).find(
                               duplicateReport.consistency[
                                   row.consistencyIndex ].message ) !=
                           std::string::npos );
                }
            }
            else if( row.kind == CompatibilityRowKind::Notice &&
                     row.notice ==
                         CompatibilityNotice::ConsistencySuppressesCollisions )
            {
                duplicateSuppressNotice = true;
            }
        }
        CHECK( duplicateConsistencyRow );
        CHECK( duplicateSuppressNotice );

        // Classification presentation: Undetermined is distinct from a
        // confirmed error and from coexistence/replacement/merge.
        JointCompatibilityReport toneReport;
        const JointCollisionClass classes[] = {
            JointCollisionClass::Coexisting,
            JointCollisionClass::Mergeable,
            JointCollisionClass::PriorityReplacement,
            JointCollisionClass::Undetermined,
            JointCollisionClass::PotentialIncompatibility };
        const CompatibilityTone expectedTones[] = {
            CompatibilityTone::Coexisting,
            CompatibilityTone::Mergeable,
            CompatibilityTone::Replacement,
            CompatibilityTone::Undetermined,
            CompatibilityTone::Error };
        for( int i = 0; i < 5; ++i )
        {
            JointCollision collision;
            collision.surface = JointCollisionSurface::VfsMountedPath;
            collision.path = std::string( "tone_" ) +
                             std::to_string( i ) + ".p3d";
            collision.classification = classes[ i ];
            collision.rationale = "rationale";
            collision.severity = i == 4
                ? DiagnosticSeverity::Error : DiagnosticSeverity::Info;
            toneReport.collisions.push_back( collision );
        }
        view.SetReport( &toneReport );
        std::size_t collisionRowCount = 0;
        const std::vector< CompatibilityRow >& toneRows =
            view.GetGlobalRows();
        for( std::size_t i = 0; i < toneRows.size(); ++i )
        {
            const CompatibilityRow& row = toneRows[ i ];
            if( row.kind != CompatibilityRowKind::Collision )
            {
                continue;
            }
            CHECK( row.collisionIndex < toneReport.collisions.size() );
            if( row.collisionIndex < toneReport.collisions.size() )
            {
                CHECK( row.collisionIndex == collisionRowCount );
                CHECK( row.tone == expectedTones[ row.collisionIndex ] );
                if( row.collisionIndex == 3 )
                {
                    CHECK( row.tone != CompatibilityTone::Error );
                    CHECK( view.GetRowTitle( row ).find( "tone_3.p3d" ) !=
                           std::string::npos );
                    CHECK( view.GetRowBadge( row ).find(
                               "INDETERMINADO" ) != std::string::npos );
                }
            }
            ++collisionRowCount;
        }
        CHECK_EQ( static_cast< unsigned int >( collisionRowCount ), 5u );
        CHECK_EQ( static_cast< unsigned int >(
                      view.GetSummary().undetermined ), 1u );
        CHECK_EQ( static_cast< unsigned int >(
                      view.GetSummary().coexisting ), 1u );
        CHECK_EQ( static_cast< unsigned int >(
                      view.GetSummary().mergeable ), 1u );
        CHECK_EQ( static_cast< unsigned int >(
                      view.GetSummary().replacements ), 1u );
        CHECK_EQ( static_cast< unsigned int >(
                      view.GetSummary().errors ), 1u );

        view.Clear();
        CHECK( !view.HasReport() );
        CHECK( view.GetGlobalRows().empty() );
        CHECK( view.GetModDetailRows().empty() );
        CHECK( !view.GetModStatus( "low.lmlm" ).known );

        RemoveTree( dir );
    }

    void TestCompatibilityModalHeadless()
    {
        using namespace MobileModLoader::Ui;
        Model model;
        model.SetViewport( 1280.0f, 720.0f );
        model.SetSection( Section::Mods );
        model.SetItemCount( 6 );

        const Layout& layout = model.GetLayout();
        (void)layout;
        const Rect hiddenDiagnostic = model.GetItemDiagnosticRect( 0 );
        CHECK( model.HitTest(
            hiddenDiagnostic.x + hiddenDiagnostic.width * 0.5f,
            hiddenDiagnostic.y + hiddenDiagnostic.height * 0.5f ).action !=
            Action::OpenModDiagnostic );
        model.SetModDependencyButtonVisible( true );
        const Rect diagnostic = model.GetItemDiagnosticRect( 0 );
        const Rect gear = model.GetItemGearRect( 0 );
        CHECK_EQ( diagnostic.width, gear.width );
        CHECK_EQ( diagnostic.height, gear.height );
        CHECK( model.HitTest(
            diagnostic.x + diagnostic.width * 0.5f,
            diagnostic.y + diagnostic.height * 0.5f ) ==
            Hit( Action::OpenModDiagnostic, 0 ) );
        CHECK( model.HitTest(
            gear.x + gear.width * 0.5f,
            gear.y + gear.height * 0.5f ) ==
            Hit( Action::OpenSettings, 0 ) );

        model.OpenModDetail( 2, 9, 42 );
        CHECK( model.IsCompatibilityModalOpen() );
        CHECK( model.GetCompatibilityModalKind() ==
               CompatibilityModalKind::ModDetail );
        CHECK_EQ( model.GetCompatibilityModalModIndex(), 2 );
        CHECK_EQ( model.GetCompatibilityModalReportRevision(), 42ULL );
        CHECK_EQ( model.GetCompatibilityModalRowCount(), 9u );
        CHECK( !model.IsSettingsOpen() );
        const Layout& modalLayout = model.GetLayout();
        CHECK( model.HitTest(
            modalLayout.compatibilityClose.x +
                modalLayout.compatibilityClose.width * 0.5f,
            modalLayout.compatibilityClose.y +
                modalLayout.compatibilityClose.height * 0.5f ) ==
            Hit( Action::CloseCompatibilityModal ) );
        CHECK( model.HitTest(
            modalLayout.playButton.x +
                modalLayout.playButton.width * 0.5f,
            modalLayout.playButton.y +
                modalLayout.playButton.height * 0.5f ) == Hit() );
        CHECK( model.GetCompatibilityMaxScroll() > 0.0f );
        const float contentX =
            modalLayout.compatibilityList.x +
            modalLayout.compatibilityList.width * 0.5f;
        const float contentY =
            modalLayout.compatibilityList.y +
            modalLayout.compatibilityList.height * 0.5f;
        CHECK( model.HitTest( contentX, contentY ) ==
               Hit( Action::List ) );

        const float mainScrollBefore = model.GetScrollOffset();
        PointerController pointer;
        CHECK( pointer.OnDown( model, contentX, contentY ).action ==
               Action::List );
        pointer.OnMove( model, contentX, contentY - 40.0f );
        CHECK( model.GetCompatibilityScrollOffset() > 0.0f );
        CHECK_EQ( model.GetScrollOffset(), mainScrollBefore );
        pointer.OnUp( model, contentX, contentY - 40.0f );
        const Rect row0 = model.GetCompatibilityRowRect( 0 );
        const Rect row1 = model.GetCompatibilityRowRect( 1 );
        CHECK( row1.y > row0.y );
        model.SetCompatibilityScrollOffset( 1000000.0f );
        CHECK_EQ( model.GetCompatibilityScrollOffset(),
                  model.GetCompatibilityMaxScroll() );
        model.ScrollBy( -1000000.0f );
        CHECK_EQ( model.GetCompatibilityScrollOffset(), 0.0f );

        model.SetViewport( 800.0f, 1200.0f );
        CHECK( model.GetCompatibilityScrollOffset() <=
               model.GetCompatibilityMaxScroll() );
        const Layout& resized = model.GetLayout();
        CHECK( resized.compatibilityClose.x >= resized.compatibilityPanel.x );
        CHECK( resized.compatibilityClose.Right() <=
               resized.compatibilityPanel.Right() );

        model.CloseCompatibilityModal();
        CHECK( !model.IsCompatibilityModalOpen() );
        CHECK_EQ( model.GetCompatibilityScrollOffset(), 0.0f );
        CHECK( model.HitTest(
            resized.playButton.x + resized.playButton.width * 0.5f,
            resized.playButton.y + resized.playButton.height * 0.5f ) ==
            Hit( Action::Play ) );

        model.OpenCompatibilityReport( 3, 55 );
        CHECK( model.IsCompatibilityModalOpen() );
        CHECK( model.GetCompatibilityModalKind() ==
               CompatibilityModalKind::Report );
        CHECK_EQ( model.GetCompatibilityModalModIndex(), -1 );
        CHECK_EQ( model.GetCompatibilityModalReportRevision(), 55ULL );
        CHECK_EQ( model.GetCompatibilityModalRowCount(), 3u );
        const Layout& reportLayout = model.GetLayout();
        CHECK( model.HitTest(
            reportLayout.compatibilityClose.x +
                reportLayout.compatibilityClose.width * 0.5f,
            reportLayout.compatibilityClose.y +
                reportLayout.compatibilityClose.height * 0.5f ) ==
            Hit( Action::CloseCompatibilityModal ) );

        model.OpenModDetail( 1, 4, 55 );
        CHECK( model.IsCompatibilityModalOpen() );
        model.OpenSettings( 1, 3 );
        CHECK( !model.IsCompatibilityModalOpen() );
        CHECK( model.IsSettingsOpen() );
        model.OpenCompatibilityReport( 2, 56 );
        CHECK( !model.IsSettingsOpen() );
        CHECK( model.IsCompatibilityModalOpen() );
        CHECK_EQ( model.GetCompatibilityModalReportRevision(), 56ULL );
    }

    void TestCompatibilityLanguageReevaluation()
    {
        using namespace MobileModLoader;
        using namespace MobileModLoader::Localization;
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        SetLanguage( Language::Spanish );
        const ModContent contentA = LoadJointTestContent(
            dir, "a.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=A\n" } } );
        const ModContent contentB = LoadJointTestContent(
            dir, "b.lmlm", {
                ArchiveFile{ "Meta.ini",
                             "[Miscellaneous]\nTitle=B\n" } } );
        const std::shared_ptr< VfsSnapshot > snapshot =
            BuildJointTestSnapshot( std::vector< ModContent >{ contentA } );

        ModManager& manager = ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
        CHECK( GetLanguage() == Language::Spanish );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "a.lmlm", true ) );
        CHECK( manager.SetModEnabled( "b.lmlm", true ) );

        FakeJointSnapshotSource source;
        source.published = snapshot;
        source.revision = 1;
        source.inProgress = false;
        JointCompatibilityController controller( manager, source );
        controller.Poll();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK( controller.HasCurrentReport() );
        CHECK_EQ( controller.GetEvaluationCount(), 1ULL );
        CHECK_EQ( controller.GetReportRevision(), 1ULL );
        CHECK_EQ( source.beginCalls, 0 );
        const JointCompatibilityReport* report =
            controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            bool foundSpanish = false;
            for( std::size_t i = 0; i < report->consistency.size(); ++i )
            {
                if( report->consistency[ i ].message ==
                    "Mod valido habilitado ausente del snapshot: b.lmlm." )
                {
                    foundSpanish = true;
                }
            }
            CHECK( foundSpanish );
        }

        // Changing the UI language re-evaluates the cached input without a
        // VFS refresh, so messages already stored in the report update too.
        SetLanguage( Language::English );
        controller.ReevaluateCurrentReport();
        CHECK( controller.GetState() == JointCompatibilityState::Ready );
        CHECK_EQ( controller.GetEvaluationCount(), 2ULL );
        CHECK_EQ( controller.GetReportRevision(), 2ULL );
        CHECK_EQ( source.beginCalls, 0 );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            bool foundEnglish = false;
            for( std::size_t i = 0; i < report->consistency.size(); ++i )
            {
                if( report->consistency[ i ].message ==
                    "Enabled valid mod missing from snapshot: b.lmlm." )
                {
                    foundEnglish = true;
                }
            }
            CHECK( foundEnglish );
        }

        SetLanguage( Language::Spanish );
        controller.ReevaluateCurrentReport();
        CHECK_EQ( controller.GetEvaluationCount(), 3ULL );
        CHECK_EQ( controller.GetReportRevision(), 3ULL );
        report = controller.GetCurrentReport();
        CHECK( report != NULL );
        if( report != NULL )
        {
            bool foundSpanishAgain = false;
            for( std::size_t i = 0; i < report->consistency.size(); ++i )
            {
                if( report->consistency[ i ].message ==
                    "Mod valido habilitado ausente del snapshot: b.lmlm." )
                {
                    foundSpanishAgain = true;
                }
            }
            CHECK( foundSpanishAgain );
        }

        // Live language switching also updates the view model's badge text.
        SetLanguage( Language::German );
        controller.ReevaluateCurrentReport();
        {
            MobileModLoader::Ui::CompatibilityViewModel localizedView;
            localizedView.SetReport( controller.GetCurrentReport() );
            const MobileModLoader::Ui::CompatibilityModStatus status =
                localizedView.GetModStatus( "b.lmlm" );
            CHECK( status.known );
            CHECK_EQ( status.badge, std::string( "W:1" ) );
        }
        SetLanguage( Language::Spanish );
        controller.ReevaluateCurrentReport();
        CHECK_EQ( controller.GetEvaluationCount(), 5ULL );
        CHECK_EQ( controller.GetReportRevision(), 5ULL );

        // No-op while no current report is exposed.
        FakeJointSnapshotSource updatingSource;
        updatingSource.published = snapshot;
        updatingSource.revision = 1;
        updatingSource.inProgress = true;
        JointCompatibilityController updating( manager, updatingSource );
        updating.ReevaluateCurrentReport();
        CHECK( !updating.HasCurrentReport() );
        CHECK_EQ( updating.GetEvaluationCount(), 0ULL );
        CHECK_EQ( updating.GetReportRevision(), 0ULL );

        manager.SetModsDirectory( std::string() );
        manager.LoadModSettings( std::string() );
        SetLanguage( Language::Spanish );
        RemoveTree( dir );
    }

    void TestFrameMath()
    {
        using namespace MobileModLoader::FrameMath;
        CHECK_EQ( TargetFrameMicros( 60 ), 16666u );
        CHECK_EQ( TargetFrameMicros( 0 ), 1000000u );
        CHECK_EQ( TargetFrameMicros( 5000 ), 1000u );
        CHECK_EQ( SleepMicrosForWork( 60, 1000u ), 15666u );
        CHECK_EQ( SleepMicrosForWork( 60, 20000u ), 0u );
        CHECK( ShouldLimitFrameRate( false, true, false, true ) );
        CHECK( !ShouldLimitFrameRate( false, true, true, false ) );
        CHECK( ShouldLimitFrameRate( true, true, true, true ) );
        CHECK( !ShouldLimitFrameRate( true, false, false, true ) );
        CHECK( std::fabs( FpsFromTotal( 60, 1000.0 ) - 60.0 ) < 0.001 );
        CHECK_EQ( FpsFromTotal( 0, 1000.0 ), 0.0 );
        const double frameMs = 1000.0 / 60.0;
        const double rmsFps = FpsFromRmsFrameMs(
            frameMs * frameMs * 60.0, 60 );
        CHECK( std::fabs( rmsFps - 60.0 ) < 0.01 );
        CHECK_EQ( FormatFrameRate( 59.94, 1 ),
                  std::string( "59.9 FPS" ) );
        CHECK_EQ( FormatFrameRate( 59.94, 0 ),
                  std::string( "60 FPS" ) );
        CHECK_EQ( FormatFrameRate( 59.94, 2 ),
                  std::string( "59.94 FPS" ) );
        CHECK_EQ( ParseColourArgb( "0xFFFFFFFF", 0x12345678u ),
                  0xFFFFFFFFu );
        CHECK_EQ( ParseColourArgb( "#FF000000", 0x12345678u ),
                  0xFF000000u );
        CHECK_EQ( ParseColourArgb( "00FF00", 0x12345678u ),
                  0xFF00FF00u );
        CHECK_EQ( ParseColourArgb( "bogus", 0x12345678u ),
                  0x12345678u );
        CHECK_EQ( ScaleColourAlpha( 0x80FFFFFFu, 0.5 ),
                  0x40FFFFFFu );
        CHECK_EQ( ScaleColourAlpha( 0xFFFFFFFFu, 2.0 ),
                  0xFFFFFFFFu );
    }

    void TestCustomSaveDataSidecar()
    {
        using MobileModLoader::CustomSaveDataEntry;
        using MobileModLoader::CustomSaveDataStore;
        using MobileModLoader::SaveIdentity;

        const std::string root = MakeTempDir();
        CHECK( !root.empty() );
        if( root.empty() )
        {
            return;
        }
        const char* oldRoot = std::getenv( "SHAR_GAME_ROOT" );
        const std::string oldRootValue = oldRoot != NULL ? oldRoot : "";
        const bool hadOldRoot = oldRoot != NULL;
        setenv( "SHAR_GAME_ROOT", root.c_str(), 1 );

        MobileModLoader::CustomSaveDataMetadata metadata;
        metadata.magicNumber = 1978;
        metadata.year = 2026;
        metadata.month = 12;
        metadata.day = 20;
        metadata.hour = 10;
        metadata.minute = 30;
        metadata.second = 0;
        metadata.level = 1;
        metadata.mission = 0;
        metadata.fileSize = 2048;

        const std::string path =
            MobileModLoader::GetCustomSaveDataPath( "Save1" );
        CHECK( !path.empty() );
        CHECK( path.find( "Save1.mmldata" ) != std::string::npos );
        CHECK( MobileModLoader::GetCustomSaveDataPath( "../Save1" ).empty() );

        std::vector< CustomSaveDataEntry > entries;
        entries.push_back( CustomSaveDataEntry(
            "PerLevelCoinCount/bank.0", "42" ) );
        entries.push_back( CustomSaveDataEntry( "ModA/key", "value" ) );
        std::string message;
        CHECK( MobileModLoader::SaveCustomSaveData(
            "Save1", metadata, NULL, entries, message ) );
        CHECK( !message.empty() );

        std::vector< CustomSaveDataEntry > loaded;
        CHECK( MobileModLoader::LoadCustomSaveData(
            "Save1", metadata, loaded, message ) );
        CHECK_EQ( loaded.size(), static_cast< std::size_t >( 2 ) );
        std::map< std::string, std::string > byName;
        for( std::size_t i = 0; i < loaded.size(); ++i )
        {
            byName[ loaded[ i ].name ] = loaded[ i ].value;
        }
        CHECK_EQ( byName[ "PerLevelCoinCount/bank.0" ], std::string( "42" ) );
        CHECK_EQ( byName[ "ModA/key" ], std::string( "value" ) );

        // Another save identity must not read the sidecar.
        MobileModLoader::CustomSaveDataMetadata other = metadata;
        other.minute = 31;
        CHECK( !MobileModLoader::LoadCustomSaveData(
            "Save1", other, loaded, message ) );
        CHECK( loaded.empty() );

        // Saving with the previous identity preserves unknown records.
        std::vector< CustomSaveDataEntry > more;
        more.push_back( CustomSaveDataEntry( "ModB/key", "second" ) );
        CHECK( MobileModLoader::SaveCustomSaveData(
            "Save1", other, &metadata, more, message ) );
        CHECK( MobileModLoader::LoadCustomSaveData(
            "Save1", other, loaded, message ) );
        CHECK_EQ( loaded.size(), static_cast< std::size_t >( 3 ) );

        // Deleting removes the sidecar and its backups.
        CHECK( MobileModLoader::DeleteCustomSaveData( "Save1" ) );
        CHECK( !FileExists( path ) );
        CHECK( !MobileModLoader::LoadCustomSaveData(
            "Save1", other, loaded, message ) );

        // Corrupt files are rejected and quarantined, not applied.
        CHECK( WriteFile( path, "not-a-sidecar" ) );
        CHECK( !MobileModLoader::LoadCustomSaveData(
            "Save1", other, loaded, message ) );
        CHECK( !FileExists( path ) );

        // Store-level roundtrip and version guard.
        SaveIdentity save;
        save.magicNumber = 1978;
        save.year = 2026;
        save.month = 12;
        save.day = 20;
        save.hour = 10;
        save.minute = 30;
        save.second = 0;
        save.level = 1;
        save.mission = 0;
        save.fileSize = 2048;
        std::string bytes;
        std::string error;
        CHECK( CustomSaveDataStore::Serialize( entries, save, bytes, error ) );
        const MobileModLoader::CustomSaveDataDecodeResult decoded =
            CustomSaveDataStore::Deserialize( bytes );
        CHECK( decoded.IsOk() );
        CHECK_EQ( decoded.entries.size(), static_cast< std::size_t >( 2 ) );
        if( bytes.size() > 6 )
        {
            bytes[ 4 ] = static_cast< char >( 2 );
        }
        CHECK( !CustomSaveDataStore::Deserialize( bytes ).IsOk() );

        if( hadOldRoot )
        {
            setenv( "SHAR_GAME_ROOT", oldRootValue.c_str(), 1 );
        }
        else
        {
            unsetenv( "SHAR_GAME_ROOT" );
        }
        RemoveTree( root );
    }

    void TestRequiredHackChain()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        LspaWriter writer;
        std::vector< ArchiveFile > files;
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nTitle=SaveHack\n"
            "RequiredHack=PerLevelCoinCount\n" } );
        CHECK( writer.Write( dir + "/saves.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( dir );
        manager.LoadModSettings( dir + "/ModLoader.ini" );
        CHECK( manager.Refresh() );
        CHECK( manager.SetModEnabled( "saves.lmlm", true ) );
        CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::PerLevelCoinCount ) );
        CHECK( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomSaveData ) );
        CHECK( MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomSaveData ) );
        CHECK( !MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomModSaveData ) );
        CHECK( manager.SetModEnabled( "saves.lmlm", false ) );
        CHECK( !MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomSaveData ) );
        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }

    void TestProtectedMods()
    {
        const std::string dir = MakeTempDir();
        CHECK( !dir.empty() );
        if( dir.empty() )
        {
            return;
        }
        const std::string modsDir = dir + "/mods";
#if defined( _WIN32 )
        CHECK( _mkdir( modsDir.c_str() ) == 0 );
#else
        CHECK( mkdir( modsDir.c_str(), 0700 ) == 0 );
#endif

        LspaWriter writer;
        std::vector< ArchiveFile > files;

        // Protected by container structure.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Protected\n" } );
        files.push_back( ArchiveFile{ "Data1", "encrypted directory" } );
        files.push_back( ArchiveFile{ "Data2", "encrypted archive" } );
        CHECK( writer.Write( modsDir + "/protected.lmlm", files ) );

        // Protected by RequiredHack even though CustomFiles is visible.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini",
            "[Miscellaneous]\nRequiredHack=EncryptionSupport\nTitle=Hack\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/a.p3d", "A" } );
        CHECK( writer.Write( modsDir + "/hack.lmlm", files ) );

        // Plain mod.
        files.clear();
        files.push_back( ArchiveFile{ "Meta.ini", "[Miscellaneous]\nTitle=Plain\n" } );
        files.push_back( ArchiveFile{ "CustomFiles/art/b.p3d", "B" } );
        CHECK( writer.Write( modsDir + "/plain.lmlm", files ) );

        MobileModLoader::ModManager& manager =
            MobileModLoader::ModManager::GetInstance();
        manager.SetModsDirectory( modsDir );
        manager.LoadModSettings( std::string() );
        CHECK( manager.Refresh() );
        CHECK_EQ( static_cast< unsigned int >( manager.GetModCount() ), 1u );
        CHECK_EQ( static_cast< unsigned int >( manager.GetInvalidModCount() ), 2u );

        bool foundProtected = false;
        bool foundHack = false;
        for( std::size_t i = 0; i < manager.GetInvalidMods().size(); ++i )
        {
            const MobileModLoader::ModInfo& info = manager.GetInvalidMods()[ i ];
            CHECK( info.error.find( "no compatible" ) != std::string::npos );
            if( info.fileName == "protected.lmlm" )
            {
                foundProtected = true;
            }
            if( info.fileName == "hack.lmlm" )
            {
                foundHack = true;
            }
        }
        CHECK( foundProtected );
        CHECK( foundHack );

        // Defense in depth: the content loader also flags the container.
        MobileModLoader::ModContent protectedContent;
        std::string error;
        CHECK( MobileModLoader::ModContentLoader::Load(
            MakeModInfo( modsDir + "/protected.lmlm" ), protectedContent, error ) );
        CHECK( protectedContent.protectedMod );
        CHECK( protectedContent.files.empty() );
        CHECK( !protectedContent.protectionReason.empty() );

        manager.SetModsDirectory( std::string() );
        RemoveTree( dir );
    }
}

int main()
{
    std::printf( "Mobile Mod Loader tests (v0.6)\n" );
    TestPathUtils();
    TestIniFile();
    TestLspaArchive();
    TestModManager();
    TestUiModel();
    TestHackListModel();
    TestBuiltinHacks();
    TestHackNumericOptions();
    TestAspectRatioOptions();
    TestPointerController();
    TestModSettings();
    TestUiLocalization();
    TestLoadOrder();
    TestSha256();
    TestContentDigestChange();
    TestModListModel();
    TestTextLayout();
    TestCardTextLimits();
    TestUtf8();
    TestMetaTitleAndPathHelpers();
    TestModConfiguration();
    TestModSettingDefaults();
    TestModContentAndVfs();
    TestContentRootRules();
    TestUnknownContentRootFinding();
    TestContentFindingLegacyWarnings();
    TestContentFindingSnapshotAndLegacyApis();
    TestMultiRootVfs();
    TestCapabilities();
    TestHackRegistry();
    TestHackIdContract();
    TestHackAliasPersistence();
    TestLuaDetection();
    TestModHackSettings();
    TestHackLevelSettings();
    TestHackFileApis();
    TestOptionalHackAndAudioRedirect();
    TestPerModNamespace();
    TestBaseGameFiles();
    TestModDependencies();
    TestDependencyDeclarations();
    TestDependencyProjectionParity();
    TestCompatibilityEngineDependencies();
    TestCompatibilityEngineHacks();
    TestCompatibilityEngineConflicts();
    TestCompatibilityEngineAmbiguityAndUnknown();
    TestCompatibilityEngineOrderAndPurity();
    TestJointCompatibilityInventoryAndConsistency();
    TestJointCompatibilityVfsAndRewards();
    TestJointCompatibilitySharedContent();
    TestJointCompatibilityDeterminismAndPurity();
    TestJointCompatibilityControllerLifecycle();
    TestJointCompatibilityControllerEdgeStates();
    TestJointCompatibilityControllerWithRegistry();
    TestCompatibilityViewModelHeadless();
    TestCompatibilityModalHeadless();
    TestCompatibilityLanguageReevaluation();
    TestRewardGateAndScripts();
    TestRewardScript();
    TestRewardValidator();
    TestRewardCatalog();
    TestRewardComposer();
    TestRewardCapacity();
    TestStableRewardId();
    TestRewardSaveSerializer();
    TestRewardSaveValidator();
    TestRewardSaveStore();
    TestFrameMath();
    TestCustomSaveDataSidecar();
    TestRequiredHackChain();
    TestCustomTextSources();
    TestVfsGeneratedContent();
    TestRewardScriptComposition();
    TestModContentRewardScripts();
    TestForceOverrideOrder();
    TestModContentRegistry();
    TestDigestCacheAfterRescan();
    TestDigestCachePersistenceAndAutomaticScan();
    TestAsyncActivation();
    TestSaveFailure();
    TestCharacterizationDependencySections();
    TestCharacterizationIgnoredLauncherKeys();
    TestCharacterizationHackSettingsFile();
    TestRealModsSmoke();
    TestLspaReadRange();
    TestVfsRangeReads();
    TestRadSource();
    TestRadRedirectsAndHandlers();
    TestPathHandlerConfigurationRefresh();
    TestRadRealFcmHandlers();
    TestRadRealLongNightHandlers();
    TestRadRealFtsiyHandlers();
    TestRadRealFharHandlers();
    TestRadSourceSizeLimit();
    TestRadSourceLifetime();
    TestProtectedMods();
    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
