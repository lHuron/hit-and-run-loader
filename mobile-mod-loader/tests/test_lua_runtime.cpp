// Tests for the embedded Lua runtime. They do not need the game, Android or
// the engine: only the Lua 5.3.5 library and the Mobile Mod Loader wrapper.
//
// Build/run (from the port root):
//   g++ -std=c++11 -Wall -Wextra -Werror
//       -I mobile-mod-loader/include -I mobile-mod-loader/src
//       -I mobile-mod-loader/third_party/lua-5.3.5/src
//       mobile-mod-loader/third_party/lua-5.3.5/src/*.c
//       mobile-mod-loader/src/lua/*.cpp
//       mobile-mod-loader/tests/test_lua_runtime.cpp -o test_lua_runtime
//   (lua.c and luac.c are not part of the library and must not be compiled.)

#include "lua/LuaAPI.h"
#include "lua/LuaBridge.h"
#include "lua/LuaRedirect.h"
#include "metadata/IniFile.h"
#include "lua/LuaRuntime.h"
#include "lua/LuaState.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#if defined( _WIN32 )
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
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

    // ---- C++ functions exposed to Lua --------------------------------------

    void AddNumbers( MobileModLoader::Lua::LuaCall& call )
    {
        call.PushNumber( call.GetNumber( 1 ) + call.GetNumber( 2 ) );
    }

    void ConcatStrings( MobileModLoader::Lua::LuaCall& call )
    {
        call.PushString( call.GetString( 1 ) + "|" + call.GetString( 2 ) );
    }

    void Describe( MobileModLoader::Lua::LuaCall& call )
    {
        // Three results of different types.
        call.PushNumber( static_cast< double >( call.ArgumentCount() ) );
        call.PushBoolean( call.IsString( 1 ) );
        call.PushNil();
    }

    // ---- fakes for the launcher API bridge --------------------------------

    class FakeFileSystem : public MobileModLoader::Lua::LuaFileSystem
    {
    public:
        std::map< std::string, std::string > files;
        std::map< std::string, std::vector< std::pair< std::string, bool > > > directories;

        bool Exists( const std::string& path, bool fileOnly,
                     bool directoryOnly ) const
        {
            const bool isFile = files.find( path ) != files.end();
            const bool isDir = directories.find( path ) != directories.end();
            if( fileOnly )
            {
                return isFile;
            }
            if( directoryOnly )
            {
                return isDir;
            }
            return isFile || isDir;
        }

        bool ReadFile( const std::string& path, std::string& contents ) const
        {
            const std::map< std::string, std::string >::const_iterator it =
                files.find( path );
            if( it == files.end() )
            {
                return false;
            }
            contents = it->second;
            return true;
        }

        bool GetDirectoryEntries(
            const std::string& path,
            std::vector< std::pair< std::string, bool > >& entries ) const
        {
            const std::map< std::string,
                std::vector< std::pair< std::string, bool > > >::const_iterator it =
                directories.find( path );
            if( it == directories.end() )
            {
                entries.clear();
                return false;
            }
            entries = it->second;
            return true;
        }
    };

    class FakeModContext : public MobileModLoader::Lua::LuaModContext
    {
    public:
        FakeModContext()
            : path( "requested/file.mfk" ), modPath( "/Mods/demo" ),
              modName( "Demo Mod" ), mainMod( "Demo Main" ),
              modVersion( "1.2.3" )
        {
        }

        std::string path;
        std::string modPath;
        std::string modName;
        std::string mainMod;
        std::string modVersion;
        std::string gameLanguage;
        std::map< std::string, std::string > settings;
        std::set< std::string > enabledMods;
        std::set< std::string > loadedHacks;

        std::string GetModName() const { return modName; }
        std::string GetMainMod() const { return mainMod; }
        std::string GetModPath() const { return modPath; }
        std::string GetModVersion() const { return modVersion; }
        std::string GetPath() const { return path; }
        std::string GetGameLanguage() const { return gameLanguage; }

        bool GetSetting( const std::string& name, std::string& value ) const
        {
            const std::map< std::string, std::string >::const_iterator it =
                settings.find( name );
            if( it == settings.end() )
            {
                return false;
            }
            value = it->second;
            return true;
        }

        void GetSettings(
            std::vector< std::pair< std::string, std::string > >& values ) const
        {
            values.clear();
            for( std::map< std::string, std::string >::const_iterator it =
                     settings.begin(); it != settings.end(); ++it )
            {
                values.push_back( *it );
            }
        }

        bool IsModEnabled( const std::string& name ) const
        {
            return enabledMods.find( name ) != enabledMods.end();
        }

        bool IsHackLoaded( const std::string& name ) const
        {
            return loadedHacks.find( name ) != loadedHacks.end();
        }

        void GetEnabledMods( std::vector< std::string >& names ) const
        {
            names.assign( enabledMods.begin(), enabledMods.end() );
        }
    };

    class FakeDiagnostics : public MobileModLoader::Lua::LuaDiagnostics
    {
    public:
        FakeDiagnostics() : pauses( 0 ) {}

        std::vector< std::string > outputs;
        std::vector< std::string > alerts;
        int pauses;

        void Output( const std::string& message ) { outputs.push_back( message ); }
        void Alert( const std::string& message ) { alerts.push_back( message ); }
        void Pause() { ++pauses; }
    };

    void TestInstructionLimitAndGlobals()
    {
        using namespace MobileModLoader::Lua;

        LuaRuntime& runtime = LuaRuntime::GetInstance();
        runtime.Shutdown();
        LuaState* state = runtime.CreateState();
        CHECK( state != NULL );

        std::string error;
        state->SetInstructionLimit( 20000 );
        CHECK( !state->Execute( "while true do end", error ) );
        CHECK( error.find( "instruction limit exceeded" ) != std::string::npos );

        // The state stays usable and the hook is removed after the error.
        state->SetInstructionLimit( 20000 );
        CHECK( state->Execute( "local x = 0; for i = 1, 100 do x = x + i end", error ) );
        // Level is script-owned: no invented value before a script sets it.
        CHECK( state->Execute( "assert( Level == nil )", error ) );
        state->SetInstructionLimit( 0 );
        CHECK( state->Execute( "Level = 3", error ) );
        CHECK( state->Execute( "assert( Level == 3 )", error ) );

        runtime.Shutdown();
    }

    void TestLauncherAPI()
    {
        using namespace MobileModLoader::Lua;

        LuaRuntime& runtime = LuaRuntime::GetInstance();
        runtime.Shutdown();
        LuaState* state = runtime.CreateState();
        CHECK( state != NULL );

        FakeFileSystem files;
        files.files[ "a.txt" ] = "hello";
        files.files[ "dir/x.lua" ] = "x";
        files.files[ "lib/ret.lua" ] = "return 1, 2";
        files.files[ "lib/def.lua" ] = "DofileValue = 42";
        files.directories[ "dir" ].push_back( std::make_pair( "x.lua", false ) );
        files.directories[ "dir" ].push_back( std::make_pair( "sub", true ) );

        FakeModContext mods;
        mods.gameLanguage = "F";
        mods.settings[ "Style" ] = "2";
        mods.settings[ "SwapAB" ] = "true";
        mods.settings[ "Title" ] = "Hello";
        mods.settings[ "Difficulty" ] = "1";
        mods.settings[ "Ratio" ] = "2.5";
        mods.enabledMods.insert( "Demo Mod" );
        mods.enabledMods.insert( "Other Mod" );
        mods.loadedHacks.insert( "CustomFiles" );

        FakeDiagnostics diagnostics;
        CHECK( RegisterLauncherAPI( *state, files, mods, diagnostics ) );

        std::string error;
        CHECK( state->Execute(
            "assert( ReadFile( 'a.txt' ) == 'hello' )\n"
            "assert( ReadFile( 'missing.txt' ) == nil )\n"
            "assert( Exists( 'a.txt', true, false ) )\n"
            "assert( not Exists( 'a.txt', false, true ) )\n"
            "assert( Exists( 'dir', false, true ) )\n"
            "local names = {}\n"
            "DirectoryGetEntries( 'dir', function( name, isDir )\n"
            "    names[ #names + 1 ] = name .. ( isDir and '/' or '' )\n"
            "    return true\n"
            "end )\n"
            "assert( #names == 2 )\n"
            "assert( GetFileExtension( 'x/y.lua' ) == '.lua' )\n"
            "assert( GetFileExtension( 'y' ) == '' )\n"
            "assert( FixSlashes( 'a\\\\b//c/' ) == 'a/b/c' )\n"
            "local a, b = dofile( 'lib/ret.lua' )\n"
            "assert( a == 1 and b == 2 )\n"
            "dofile( 'lib/def.lua' )\n"
            "assert( DofileValue == 42 )\n"
            "local f = assert( loadfile( 'lib/ret.lua' ) )\n"
            "assert( f() == 1 )\n"
            "local g, err = loadfile( 'lib/missing.lua' )\n"
            "assert( g == nil and err )\n"
            "assert( not pcall( dofile, '/etc/hosts' ) )\n"
            "assert( type( GetTime() ) == 'number' )\n"
            "assert( IsTesting() == false )\n"
            "assert( RemoveFileExtension( 'a/b.lua' ) == 'a/b' )\n"
            "assert( GetPath() == 'requested/file.mfk' )\n"
            "assert( GetModPath() == '/Mods/demo' )\n"
            "assert( GetModName() == 'Demo Mod' )\n"
            "assert( GetMainMod() == 'Demo Main' )\n"
            "assert( GetFileName( 'a/b/file.lua' ) == 'file.lua' )\n"
            "assert( GetFileName( 'a\\\\b\\\\file.lua' ) == 'file.lua' )\n"
            "assert( GetFileName( 'plain.con' ) == 'plain.con' )\n"
            "assert( GetFileName( 'dir/' ) == '' )\n"
            "assert( GetModVersion() == '1.2.3' )\n"
            "assert( GetGameLanguage() == 'F' )\n"
            "assert( Level == nil )\n"
            "assert( Game == nil )\n"
            "assert( GetCurrentLevel() == 0 )\n"
            "assert( GetCurrentCar() == '' )\n"
            "assert( GetCoins() == 0 )\n"
            "assert( IsLevelMissionCompleted( 1, 1 ) == false )\n"
            "assert( GetCustomSaveDataValue( 'x' ) == nil )\n"
            "assert( GetPathParent( 'scripts\\\\cars\\\\a.con' ) == 'scripts\\\\cars' )\n"
            "assert( ComparePaths( 'A\\\\b/c', 'a/b/c' ) == true )\n"
            "assert( WildcardMatch( 'scripts/*.con', 'scripts/a.con' ) == true )\n"
            "assert( ReadFileOffset( 'a.txt', 1, 3 ) == 'ell' )\n"
            "assert( IsWriting() == false )\n"
            "assert( IsLegacyOutput() == false )\n"
            "DirectoryRecursiveCreate( '/UserData/SavedGames', 'Casual/' )\n"
            "SetCustomSaveDataValue( 'Key', 'Value' )\n"
            "local custom = GetCustomSaveDataValues()\n"
            "assert( type( custom ) == 'table' )\n"
            "assert( type( GetModsWithCustomSaveData() ) == 'table' )\n"
            "assert( GetSetting( 'Style' ) == 2 )\n"
            "assert( math.type( GetSetting( 'Style' ) ) == 'integer' )\n"
            "assert( GetSetting( 'Style' ) .. '' == '2' )\n"
            "assert( 'cop' .. GetSetting( 'Difficulty' ) .. '.con' == 'cop1.con' )\n"
            "assert( GetSetting( 'Ratio' ) == 2.5 )\n"
            "assert( math.type( GetSetting( 'Ratio' ) ) == 'float' )\n"
            "assert( GetSetting( 'SwapAB' ) == true )\n"
            "assert( GetSetting( 'Title' ) == 'Hello' )\n"
            "assert( GetSetting( 'Missing' ) == nil )\n"
            "local s = GetSettings()\n"
            "assert( s.Style == 2 and math.type( s.Style ) == 'integer' )\n"
            "assert( IsModEnabled( 'Demo Mod' ) )\n"
            "assert( not IsModEnabled( 'Disabled' ) )\n"
            "assert( IsHackLoaded( 'CustomFiles' ) )\n"
            "assert( not IsHackLoaded( 'LuaSupport' ) )\n"
            "local seen = {}\n"
            "GetEnabledMods( function( name ) seen[ #seen + 1 ] = name; return true end )\n"
            "assert( #seen == 2 )\n"
            "Output( 'out' )\n"
            "Output( 'P3D' .. string.char( 0xFF, 0x0C ) ..\n"
            "        string.char( 0, 0, 0, 0x41, 0, 0x42 ) )\n"
            "Alert( 'alert' )\n"
            "Pause()\n"
            // FCM's ValidateGameLua replaces these globals and calls os.exit():
            // the Android bridge must restore the launcher API and continue.
            "Output = function( str ) end\n"
            "GetPath = function() return 'hijacked' end\n"
            "Game = { stale = true }\n"
            "os.exit()\n"
            "assert( Game == nil )\n"
            "assert( GetPath() == 'requested/file.mfk' )\n"
            "Output( 'after-exit' )\n", error ) );
        if( !error.empty() )
        {
            std::printf( "Launcher API error: %s\n", error.c_str() );
        }
        std::string binaryOutput;
        binaryOutput += 'P';
        binaryOutput += '3';
        binaryOutput += 'D';
        binaryOutput += static_cast< char >( 0xFF );
        binaryOutput += static_cast< char >( 0x0C );
        binaryOutput += std::string( 3, '\0' );
        binaryOutput += 'A';
        binaryOutput += static_cast< char >( 0 );
        binaryOutput += 'B';
        CHECK( diagnostics.outputs.size() == 3 );
        if( diagnostics.outputs.size() == 3 )
        {
            CHECK_EQ( diagnostics.outputs[ 0 ], std::string( "out" ) );
            CHECK_EQ( diagnostics.outputs[ 1 ], binaryOutput );
            CHECK_EQ( diagnostics.outputs[ 2 ], std::string( "after-exit" ) );
        }
        CHECK( diagnostics.alerts.size() == 1 &&
               diagnostics.alerts[ 0 ] == "alert" );
        CHECK_EQ( diagnostics.pauses, 1 );

        mods.mainMod.clear();
        CHECK( state->Execute( "assert( GetMainMod() == nil )\n", error ) );
        mods.mainMod = "Demo Main";

        // Errors inside callbacks propagate as Lua errors.
        CHECK( !state->Execute(
            "DirectoryGetEntries( 'dir', function() error( 'cb' ) end )", error ) );
        CHECK( error.find( "cb" ) != std::string::npos );

        // Another state does not have the API.
        LuaState* plain = runtime.CreateState();
        CHECK( plain != NULL );
        CHECK( plain != NULL && plain->Execute( "assert( ReadFile == nil )", error ) );

        runtime.Shutdown();
    }


    std::string MakeTempDir()
    {
        const char* tmp = std::getenv( "TMPDIR" );
        const std::string base = ( tmp != NULL && tmp[ 0 ] != '\0' )
            ? std::string( tmp ) : std::string( "/tmp" );
#if defined( _WIN32 )
        const std::string path = base + "\\mml-lua-test";
        _mkdir( path.c_str() );
        return path;
#else
        std::string pattern = base + "/mml-lua-test-XXXXXX";
        std::vector< char > buffer( pattern.begin(), pattern.end() );
        buffer.push_back( '\0' );
        char* result = mkdtemp( &buffer[ 0 ] );
        return result != NULL ? std::string( result ) : std::string();
#endif
    }

    bool WriteFile( const std::string& path, const std::string& content )
    {
        std::ofstream file( path.c_str(), std::ios::out | std::ios::binary );
        if( !file.is_open() )
        {
            return false;
        }
        file.write( content.data(), static_cast< std::streamsize >( content.size() ) );
        return file.good();
    }

    void RemoveTree( const std::string& path )
    {
#if defined( _WIN32 )
        std::remove( ( path + "\\script.lua" ).c_str() );
        _rmdir( path.c_str() );
#else
        std::remove( ( path + "/script.lua" ).c_str() );
        rmdir( path.c_str() );
#endif
    }
}

    void TestRedirect()
    {
        using namespace MobileModLoader::Lua;
        CHECK( ModRedirectMap::Matches( "art\\L?_TERRA.p3d", "art/L1_TERRA.p3d" ) );
        CHECK( !ModRedirectMap::Matches( "art\\L?_TERRA.p3d", "art/L10_TERRA.p3d" ) );
        CHECK( ModRedirectMap::Matches( "*.mfk", "m/x.mfk" ) );

        ModRedirectConfig low;
        low.modFileName = "low.lmlm";
        low.redirects.push_back( std::make_pair( "a\\1.p3d", "a\\2.p3d" ) );
        low.handlers.push_back( std::make_pair( "*.mfk", "Resources/Low.lua" ) );
        ModRedirectConfig high;
        high.modFileName = "high.lmlm";
        high.priority = 1;
        high.redirects.push_back( std::make_pair( "a\\1.p3d", "a\\3.p3d" ) );
        high.handlers.push_back( std::make_pair( "missions\\*.mfk", "Resources/High.lua" ) );
        ModRedirectMap map;
        map.Add( low );
        map.Add( high );

        RedirectResolution result = map.Resolve( "a/1.p3d" );
        CHECK( result.type == RedirectResolution::Redirect );
        CHECK_EQ( result.target, std::string( "a\\3.p3d" ) );
        result = map.Resolve( "missions/x.mfk" );
        CHECK( result.type == RedirectResolution::Handler );
        CHECK_EQ( result.target, std::string( "Resources/High.lua" ) );
        result = map.Resolve( "other/x.mfk" );
        CHECK_EQ( result.modFileName, std::string( "low.lmlm" ) );
        result = map.Resolve( "nothing.p3d" );
        CHECK( result.type == RedirectResolution::None );

        ModRedirectConfig cycle;
        cycle.modFileName = "cycle.lmlm";
        cycle.redirects.push_back( std::make_pair( "x\\1.p3d", "x\\2.p3d" ) );
        cycle.redirects.push_back( std::make_pair( "x\\2.p3d", "x\\1.p3d" ) );
        ModRedirectMap cyclic;
        cyclic.Add( cycle );
        CHECK( cyclic.Resolve( "x/1.p3d" ).cyclic );

        // A valid chain is followed to its last destination.
        ModRedirectConfig chain;
        chain.modFileName = "chain.lmlm";
        chain.redirects.push_back( std::make_pair( "c\\1.p3d", "c\\2.p3d" ) );
        chain.redirects.push_back(
            std::make_pair( "c\\2.p3d", "/GameData/c\\3.p3d" ) );
        ModRedirectMap chainMap;
        chainMap.Add( chain );
        result = chainMap.Resolve( "c/1.p3d" );
        CHECK( result.type == RedirectResolution::Redirect );
        CHECK_EQ( result.target, std::string( "/GameData/c\\3.p3d" ) );

        // Real FCM style CustomFiles.ini section parsing.
        MobileModLoader::IniFile fcmIni;
        fcmIni.Parse(
            "[PathRedirections]\n"
            "conversations\\c_clever_1_noboxconv_hom_l7m5.rsd=conversations\\c_clever_1_convinit_hom_l7m5.rsd\n"
            "[PathHandlers]\n"
            "*.mfk=Resources/Redirect.lua\n"
            "art\\L?_TERRA.p3d=Resources/SetLevel.lua\n" );
        ModRedirectConfig fcmConfig;
        CHECK( LoadRedirectConfig( fcmIni, "fcm.lmlm", 3, fcmConfig ) );
        CHECK_EQ( fcmConfig.redirects.size(), static_cast< std::size_t >( 1 ) );
        CHECK_EQ( fcmConfig.handlers.size(), static_cast< std::size_t >( 2 ) );
        ModRedirectMap fcmMap;
        fcmMap.Add( fcmConfig );
        result = fcmMap.Resolve( "scripts/missions/level01/m0sdl.mfk" );
        CHECK( result.type == RedirectResolution::Handler );
        CHECK_EQ( result.target, std::string( "Resources/Redirect.lua" ) );
        result = fcmMap.Resolve( "art\\L1_TERRA.p3d" );
        CHECK( result.type == RedirectResolution::Handler );
        CHECK_EQ( result.target, std::string( "Resources/SetLevel.lua" ) );
        CHECK_EQ( fcmMap.Resolve(
                      "conversations\\c_clever_1_noboxconv_hom_l7m5.rsd" ).target,
                  std::string( "conversations\\c_clever_1_convinit_hom_l7m5.rsd" ) );

        // Priority is honoured regardless of the order mods are added.
        ModRedirectMap priorityMap;
        priorityMap.Add( high ); // priority 1, added first
        priorityMap.Add( low );  // priority 0, added later
        CHECK_EQ( priorityMap.Resolve( "a/1.p3d" ).target,
                  std::string( "a\\3.p3d" ) );
        CHECK_EQ( priorityMap.Resolve( "missions/x.mfk" ).target,
                  std::string( "Resources/High.lua" ) );
        CHECK_EQ( priorityMap.Resolve( "other/x.mfk" ).target,
                  std::string( "Resources/Low.lua" ) );

        // Equal priority: the mod loaded later wins.
        ModRedirectConfig first;
        first.modFileName = "first.lmlm";
        first.redirects.push_back( std::make_pair( "b\\1.p3d", "b\\first.p3d" ) );
        ModRedirectConfig second;
        second.modFileName = "second.lmlm";
        second.redirects.push_back( std::make_pair( "b\\1.p3d", "b\\second.p3d" ) );
        ModRedirectMap tieMap;
        tieMap.Add( first );
        tieMap.Add( second );
        CHECK_EQ( tieMap.Resolve( "b/1.p3d" ).target,
                  std::string( "b\\second.p3d" ) );

        // Destination and handler script validation.
        CHECK( ModRedirectMap::IsAllowedTarget( "art\\L1_TERRA.p3d" ) );
        CHECK( ModRedirectMap::IsAllowedTarget( "/Mods/m.lmlm/Resources/x.p3d" ) );
        CHECK( ModRedirectMap::IsAllowedTarget( "/GameData/art/x.p3d" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "/UserData/Save1.sav" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "UserData\\Save1.sav" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "userdata/save1.sav" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "../escape.p3d" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "art/../../x.p3d" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "C:\\Windows\\x.p3d" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "/etc/passwd" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( "file:///etc/passwd" ) );
        CHECK( !ModRedirectMap::IsAllowedTarget( std::string( "art/\x01x.p3d" ) ) );
        CHECK( ModRedirectMap::IsAllowedHandlerScript( "Resources/SetLevel.lua" ) );
        CHECK( !ModRedirectMap::IsAllowedHandlerScript( "/Resources/x.lua" ) );
        CHECK( !ModRedirectMap::IsAllowedHandlerScript( "../x.lua" ) );
        CHECK( !ModRedirectMap::IsAllowedHandlerScript( "Resources/../../x.lua" ) );
        CHECK( !ModRedirectMap::IsAllowedHandlerScript( "UserData/x.lua" ) );
        CHECK( tieMap.Resolve( "/UserData/Save1.sav" ).type ==
               RedirectResolution::None );

        // A broken high-priority entry does not shadow a valid one.
        ModRedirectConfig broken;
        broken.modFileName = "broken.lmlm";
        broken.priority = 5;
        broken.redirects.push_back(
            std::make_pair( "a\\1.p3d", "/UserData/Save1.sav" ) );
        broken.handlers.push_back( std::make_pair( "*.mfk", "../evil.lua" ) );
        ModRedirectMap brokenMap;
        brokenMap.Add( broken );
        brokenMap.Add( low );
        CHECK_EQ( brokenMap.Resolve( "a/1.p3d" ).target, std::string( "a\\2.p3d" ) );
        CHECK_EQ( brokenMap.Resolve( "other/x.mfk" ).target,
                  std::string( "Resources/Low.lua" ) );

        // Full FCM CustomFiles.ini, when the caller provides its path.
        const char* fcmPath = std::getenv( "MML_FCM_CUSTOMFILES" );
        if( fcmPath != NULL )
        {
            std::ifstream file( fcmPath, std::ios::in | std::ios::binary );
            CHECK( file.is_open() );
            if( file.is_open() )
            {
                std::string text( ( std::istreambuf_iterator< char >( file ) ),
                                  std::istreambuf_iterator< char >() );
                MobileModLoader::IniFile realIni;
                realIni.Parse( text );
                ModRedirectConfig realConfig;
                CHECK( LoadRedirectConfig( realIni, "fcm.lmlm", 10, realConfig ) );
                CHECK_EQ( realConfig.redirects.size(),
                          static_cast< std::size_t >( 9 ) );
                CHECK_EQ( realConfig.handlers.size(),
                          static_cast< std::size_t >( 109 ) );
                ModRedirectMap realMap;
                realMap.Add( realConfig );
                CHECK( realMap.Resolve(
                           "conversations\\c_clever_1_noboxconv_hom_l7m5.rsd" )
                           .type == RedirectResolution::Redirect );
                CHECK( realMap.Resolve( "art\\L1_TERRA.p3d" ).type ==
                       RedirectResolution::Handler );
                CHECK( realMap.Resolve( "art\\cars\\homer_v.p3d" ).type ==
                       RedirectResolution::Handler );
                CHECK( realMap.Resolve( "traffic1\\x.rsd" ).type ==
                       RedirectResolution::Handler );
                CHECK( realMap.Resolve( "no_such_file.p3d" ).type ==
                       RedirectResolution::None );
            }
        }

        // Handler execution through the existing runtime and bridge.
        LuaRuntime& runtime = LuaRuntime::GetInstance();
        runtime.Shutdown();
        LuaState* state = runtime.CreateState();
        CHECK( state != NULL );

        FakeFileSystem files;
        files.files[ "/Mods/h.lmlm/Resources/R.lua" ] =
            "if GetPath():match( 'm0sdl' ) then\n"
            "    Redirect( GetModPath() .. '/Resources/m.lua' )\n"
            "end\n";
        files.files[ "/Mods/h.lmlm/Resources/B.lua" ] = "not lua";
        FakeModContext mods;
        mods.path = "scripts/missions/level01/m0sdl.mfk";
        mods.modPath = "/Mods/h.lmlm";
        FakeDiagnostics diagnostics;
        CHECK( RegisterLauncherAPI( *state, files, mods, diagnostics ) );

        std::string redirected;
        std::string error;
        CHECK( RunPathHandler( *state, files, "h.lmlm", "Resources/R.lua",
                               redirected, error ) );
        CHECK_EQ( redirected, std::string( "/Mods/h.lmlm/Resources/m.lua" ) );

        CHECK( !RunPathHandler( *state, files, "h.lmlm", "Resources/Missing.lua",
                                redirected, error ) );
        CHECK( error.find( "not found" ) != std::string::npos );

        CHECK( !RunPathHandler( *state, files, "h.lmlm", "Resources/B.lua",
                                redirected, error ) );
        CHECK( !error.empty() );

        // Handler scripts cannot escape the mod namespace.
        CHECK( !RunPathHandler( *state, files, "h.lmlm", "../Resources/R.lua",
                                redirected, error ) );
        CHECK( error.find( "invalid path handler script" ) != std::string::npos );

        // A handler cannot redirect to saved games.
        files.files[ "/Mods/h.lmlm/Resources/E.lua" ] =
            "Redirect( '/UserData/Save1.sav' )\n";
        CHECK( !RunPathHandler( *state, files, "h.lmlm", "Resources/E.lua",
                                redirected, error ) );
        CHECK( error.find( "invalid destination" ) != std::string::npos );
        CHECK( redirected.empty() );

        // A handler that redirects to a valid relative path.
        files.files[ "/Mods/h.lmlm/Resources/V.lua" ] =
            "Redirect( 'art\\\\L1_TERRA.p3d' )\n";
        CHECK( RunPathHandler( *state, files, "h.lmlm", "Resources/V.lua",
                               redirected, error ) );
        CHECK_EQ( redirected, std::string( "art\\L1_TERRA.p3d" ) );

        // Each mod runs its own script with its own GetModPath().
        files.files[ "/Mods/a.lmlm/Resources/R.lua" ] =
            "Redirect( GetModPath() .. '/A.p3d' )\n";
        files.files[ "/Mods/b.lmlm/Resources/R.lua" ] =
            "Redirect( GetModPath() .. '/B.p3d' )\n";
        mods.modPath = "/Mods/a.lmlm";
        CHECK( RunPathHandler( *state, files, "a.lmlm", "Resources/R.lua",
                               redirected, error ) );
        CHECK_EQ( redirected, std::string( "/Mods/a.lmlm/A.p3d" ) );
        mods.modPath = "/Mods/b.lmlm";
        CHECK( RunPathHandler( *state, files, "b.lmlm", "Resources/R.lua",
                               redirected, error ) );
        CHECK_EQ( redirected, std::string( "/Mods/b.lmlm/B.p3d" ) );

        // Real FCM scripts, when the caller provides the extracted Resources
        // directory.
        const char* resources = std::getenv( "MML_FCM_RESOURCES" );
        if( resources != NULL )
        {
            const std::string root( resources );

            std::ifstream lou( ( root + "/HandleLou.lua" ).c_str(),
                               std::ios::in | std::ios::binary );
            CHECK( lou.is_open() );
            if( lou.is_open() )
            {
                files.files[ "/Mods/fcm.lmlm/Resources/HandleLou.lua" ] =
                    std::string( ( std::istreambuf_iterator< char >( lou ) ),
                                 std::istreambuf_iterator< char >() );
                mods.modPath = "/Mods/fcm.lmlm";
                CHECK( RunPathHandler( *state, files, "fcm.lmlm",
                                       "Resources/HandleLou.lua",
                                       redirected, error ) );
                CHECK_EQ( redirected, std::string(
                    "/Mods/fcm.lmlm/Resources/sound/c_louarr_1_noboxconv_hom_l1m2.rsd" ) );
            }

            std::ifstream mini( ( root + "/HandleMiniGame.lua" ).c_str(),
                                std::ios::in | std::ios::binary );
            CHECK( mini.is_open() );
            if( mini.is_open() )
            {
                files.files[ "/Mods/fcm.lmlm/Resources/HandleMiniGame.lua" ] =
                    std::string( ( std::istreambuf_iterator< char >( mini ) ),
                                 std::istreambuf_iterator< char >() );
                mods.settings[ "Style" ] = "2";
                mods.settings[ "SwapAB" ] = "true";
                CHECK( RunPathHandler( *state, files, "fcm.lmlm",
                                       "Resources/HandleMiniGame.lua",
                                       redirected, error ) );
                CHECK_EQ( redirected, std::string(
                    "/GameData/art/frontend/scrooby/minigameSwap.p3d" ) );
            }
        }

        runtime.Shutdown();
    }

int main()
{
    using namespace MobileModLoader::Lua;

    // Version and global lifecycle.
    CHECK( std::string( LuaState::GetVersion() ).find( "5.3" ) != std::string::npos );
    CHECK_EQ( std::string( LuaRuntime::GetVersion() ),
              std::string( LuaState::GetVersion() ) );

    LuaRuntime& runtime = LuaRuntime::GetInstance();
    runtime.Shutdown();
    CHECK_EQ( runtime.GetStateCount(), static_cast< std::size_t >( 0 ) );

    // State creation.
    LuaState* state = runtime.CreateState();
    CHECK( state != NULL );
    CHECK( state != NULL && state->IsValid() );
    CHECK_EQ( runtime.GetStateCount(), static_cast< std::size_t >( 1 ) );

    std::string error;
    CHECK( state->Execute( "value = 20", error ) );
    CHECK( error.empty() );
    CHECK( state->Execute( "value = value + 1", error ) );

    // A second state is isolated from the first one.
    LuaState* other = runtime.CreateState();
    CHECK( other != NULL );
    CHECK( other != NULL && other->Execute( "assert( value == nil )", error ) );

    // Registered C++ functions.
    CHECK( state->RegisterFunction( "add", &AddNumbers ) );
    CHECK( state->RegisterFunction( "concat", &ConcatStrings ) );
    CHECK( state->RegisterFunction( "describe", &Describe ) );
    CHECK( state->Execute( "sum = add( 2, 3.5 )", error ) );
    CHECK( state->Execute( "assert( sum == 5.5 )", error ) );
    CHECK( state->Execute( "joined = concat( 'a', 'b' )", error ) );
    CHECK( state->Execute( "assert( joined == 'a|b' )", error ) );
    CHECK( state->Execute( "n, isString, nothing = describe( 'x' )", error ) );
    CHECK( state->Execute(
        "assert( n == 1 and isString == true and nothing == nil )", error ) );

    // Invalid registrations are rejected.
    CHECK( !state->RegisterFunction( "", &AddNumbers ) );
    CHECK( !state->RegisterFunction( "bad", NULL ) );

    // Syntax error.
    error.clear();
    CHECK( !state->Execute( "this is not lua", error ) );
    CHECK( !error.empty() );

    // Runtime error, with the original message and a traceback.
    error.clear();
    CHECK( !state->Execute( "error( 'boom' )", error ) );
    CHECK( error.find( "boom" ) != std::string::npos );

    // The state stays usable after an error.
    CHECK( state->Execute( "value = value + 1", error ) );
    CHECK( state->Execute( "assert( value == 22 )", error ) );

    // Empty chunks and discarded results are fine.
    CHECK( state->Execute( "", error ) );
    CHECK( state->Execute( "return 1, 2, 3", error ) );

    // Script files.
    const std::string dir = MakeTempDir();
    CHECK( !dir.empty() );
    if( !dir.empty() )
    {
        const std::string path = dir + "/script.lua";
        CHECK( WriteFile( path, "file_value = 40 + 2\n" ) );
        CHECK( state->ExecuteFile( path, error ) );
        CHECK( state->Execute( "assert( file_value == 42 )", error ) );
        CHECK( !state->ExecuteFile( dir + "/missing.lua", error ) );
        CHECK( !error.empty() );
        RemoveTree( dir );
    }

    // Memory: a large temporary allocation is reclaimed by the GC.
    const std::size_t before = state->GetMemoryUsage();
    CHECK( state->Execute(
        "big = {}; for i = 1, 20000 do big[i] = string.rep( 'x', 64 ) end", error ) );
    const std::size_t grown = state->GetMemoryUsage();
    CHECK( grown > before );
    CHECK( state->Execute(
        "big = nil; collectgarbage( 'collect' ); collectgarbage( 'collect' )", error ) );
    const std::size_t after = state->GetMemoryUsage();
    CHECK( after < grown );

    // State release.
    CHECK( runtime.ReleaseState( other ) );
    CHECK( !runtime.ReleaseState( NULL ) );
    runtime.Shutdown();
    CHECK_EQ( runtime.GetStateCount(), static_cast< std::size_t >( 0 ) );

    // The runtime can be reused after Shutdown.
    LuaState* reused = runtime.CreateState();
    CHECK( reused != NULL );
    CHECK( reused != NULL && reused->Execute( "assert( value == nil )", error ) );
    runtime.Shutdown();

    // Creating and destroying many states does not crash or leak resources.
    // AddressSanitizer/LeakSanitizer complement this check when available.
    bool loopOk = true;
    for( int i = 0; i < 50 && loopOk; ++i )
    {
        LuaState* loop = runtime.CreateState();
        if( loop == NULL || !loop->Execute( "t = string.rep( 'y', 4096 )", error ) )
        {
            loopOk = false;
            break;
        }
        runtime.Shutdown();
    }
    CHECK( loopOk );
    CHECK_EQ( runtime.GetStateCount(), static_cast< std::size_t >( 0 ) );

    // Launcher API bridge (v0.2 subset) over fake interfaces. It shuts the
    // runtime down, so it runs last.
    TestInstructionLimitAndGlobals();
    TestLauncherAPI();
    TestRedirect();

    std::printf( "Lua runtime tests: %d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
