#include "LuaBridge.h"

#include "LuaState.h"
#include "Log.h"
#include <MobileModLoader.h>

extern "C"
{
#include "lua.h"
#include "lauxlib.h"
}

#include <chrono>
#include <cstddef>

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            const char* const kBridgeRegistryKey = "MML_LuaBridge";

            struct BridgeContext
            {
                const LuaFileSystem* files;
                const LuaModContext* mods;
                LuaDiagnostics* diagnostics;
            };

            BridgeContext* GetContext( lua_State* state )
            {
                lua_getfield( state, LUA_REGISTRYINDEX, kBridgeRegistryKey );
                BridgeContext* context =
                    static_cast< BridgeContext* >( lua_touserdata( state, -1 ) );
                lua_pop( state, 1 );
                return context;
            }

            // The launcher returns typed setting values: FCM compares
            // GetSetting("Style") to numbers and uses others as booleans.
            // Parse numbers with Lua's own lexer so integer settings stay Lua
            // integers ("1", not "1.0") as in the launcher's GetSetting.
            void PushSettingValue( lua_State* state, const std::string& value )
            {
                if( lua_stringtonumber( state, value.c_str() ) ==
                    value.size() + 1 )
                {
                    return;
                }
                if( value == "true" )
                {
                    lua_pushboolean( state, 1 );
                }
                else if( value == "false" )
                {
                    lua_pushboolean( state, 0 );
                }
                else
                {
                    lua_pushlstring( state, value.c_str(), value.size() );
                }
            }

            bool CallbackKeepsGoing( lua_State* state )
            {
                // A callback that returns nothing keeps going; an explicit
                // false stops.
                const bool keep = !lua_isboolean( state, -1 ) ||
                                  lua_toboolean( state, -1 ) != 0;
                lua_pop( state, 1 );
                return keep;
            }

            int ApiReadFile( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                std::string contents;
                if( context != NULL && context->files != NULL &&
                    context->files->ReadFile( path, contents ) )
                {
                    lua_pushlstring( state, contents.data(), contents.size() );
                }
                else
                {
                    lua_pushnil( state );
                }
                return 1;
            }

            int ApiExists( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                const bool fileOnly = lua_toboolean( state, 2 ) != 0;
                const bool directoryOnly = lua_toboolean( state, 3 ) != 0;
                BridgeContext* context = GetContext( state );
                const bool exists = context != NULL && context->files != NULL &&
                                    context->files->Exists( path, fileOnly,
                                                            directoryOnly );
                lua_pushboolean( state, exists ? 1 : 0 );
                return 1;
            }

            int ApiDirectoryGetEntries( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                luaL_checktype( state, 2, LUA_TFUNCTION );

                BridgeContext* context = GetContext( state );
                std::vector< std::pair< std::string, bool > > entries;
                if( context != NULL && context->files != NULL )
                {
                    context->files->GetDirectoryEntries( path, entries );
                }

                for( std::size_t i = 0; i < entries.size(); ++i )
                {
                    lua_pushvalue( state, 2 );
                    lua_pushlstring( state, entries[ i ].first.c_str(),
                                     entries[ i ].first.size() );
                    lua_pushboolean( state, entries[ i ].second ? 1 : 0 );
                    if( lua_pcall( state, 2, 1, 0 ) != LUA_OK )
                    {
                        return lua_error( state );
                    }
                    if( !CallbackKeepsGoing( state ) )
                    {
                        break;
                    }
                }
                return 0;
            }

            int ApiGetFileExtension( lua_State* state )
            {
                const std::string path( luaL_checkstring( state, 1 ) );
                const std::size_t slash = path.find_last_of( "/\\" );
                const std::size_t dot = path.find_last_of( '.' );
                if( dot != std::string::npos && dot + 1 < path.size() &&
                    ( slash == std::string::npos || dot > slash + 1 ) )
                {
                    lua_pushlstring( state, path.c_str() + dot, path.size() - dot );
                }
                else
                {
                    lua_pushliteral( state, "" );
                }
                return 1;
            }

            int ApiFixSlashes( lua_State* state )
            {
                const std::string path( luaL_checkstring( state, 1 ) );
                // The optional arguments have no documented meaning in the
                // available scripts; they are accepted and ignored.
                std::string fixed;
                fixed.reserve( path.size() );
                for ( std::size_t i = 0; i < path.size(); ++i )
                {
                    const char c = path[ i ] == '\\' ? '/' : path[ i ];
                    if( c == '/' && !fixed.empty() && fixed[ fixed.size() - 1 ] == '/' )
                    {
                        continue;
                    }
                    fixed += c;
                }
                while( fixed.size() > 1 && fixed[ fixed.size() - 1 ] == '/' )
                {
                    fixed.erase( fixed.size() - 1 );
                }
                lua_pushlstring( state, fixed.c_str(), fixed.size() );
                return 1;
            }

            int ApiRemoveFileExtension( lua_State* state )
            {
                const std::string path( luaL_checkstring( state, 1 ) );
                const std::size_t slash = path.find_last_of( "/\\" );
                const std::size_t dot = path.find_last_of( '.' );
                if( dot != std::string::npos &&
                    ( slash == std::string::npos || dot > slash + 1 ) )
                {
                    lua_pushlstring( state, path.c_str(), dot );
                }
                else
                {
                    lua_pushlstring( state, path.c_str(), path.size() );
                }
                return 1;
            }

            int ApiGetPath( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string path = context != NULL && context->mods != NULL
                    ? context->mods->GetPath() : std::string();
                lua_pushlstring( state, path.c_str(), path.size() );
                return 1;
            }

            int ApiGetModPath( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string path = context != NULL && context->mods != NULL
                    ? context->mods->GetModPath() : std::string();
                lua_pushlstring( state, path.c_str(), path.size() );
                return 1;
            }

            int ApiGetGameLanguage( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string code = context != NULL && context->mods != NULL
                    ? context->mods->GetGameLanguage() : std::string();
                lua_pushlstring( state, code.c_str(), code.size() );
                return 1;
            }

            int ApiGetTime( lua_State* state )
            {
                // Monotonic seconds as a double: scripts measure elapsed time
                // as (End - Start) * 1000 milliseconds.
                const std::chrono::steady_clock::duration since =
                    std::chrono::steady_clock::now().time_since_epoch();
                const double seconds =
                    std::chrono::duration_cast<
                        std::chrono::duration< double > >( since ).count();
                lua_pushnumber( state, static_cast< lua_Number >( seconds ) );
                return 1;
            }

            int ApiIsTesting( lua_State* state )
            {
                // The port has no launcher testing mode.
                lua_pushboolean( state, 0 );
                return 1;
            }

            // Replaces the standard dofile/loadfile: mods live inside .lmlm
            // archives, so scripts are read through the LuaFileSystem (VFS)
            // instead of the process working directory.
            int ApiDofile( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                std::string code;
                if( context == NULL || context->files == NULL ||
                    !context->files->ReadFile( path, code ) )
                {
                    return luaL_error( state, "cannot open %s", path );
                }
                lua_settop( state, 0 );
                if( luaL_loadbuffer( state, code.data(), code.size(), path ) != LUA_OK )
                {
                    return lua_error( state );
                }
                lua_call( state, 0, LUA_MULTRET );
                return lua_gettop( state );
            }

            int ApiLoadfile( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                std::string code;
                if( context == NULL || context->files == NULL ||
                    !context->files->ReadFile( path, code ) )
                {
                    lua_pushnil( state );
                    lua_pushfstring( state, "cannot open %s", path );
                    return 2;
                }
                if( luaL_loadbuffer( state, code.data(), code.size(), path ) != LUA_OK )
                {
                    return 1; // error message already on the stack
                }
                return 1; // chunk function
            }

            int ApiGetSetting( lua_State* state )
            {
                const char* name = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                std::string value;
                if( context != NULL && context->mods != NULL &&
                    context->mods->GetSetting( name, value ) )
                {
                    PushSettingValue( state, value );
                }
                else
                {
                    lua_pushnil( state );
                }
                return 1;
            }

            int ApiGetSettings( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                std::vector< std::pair< std::string, std::string > > values;
                if( context != NULL && context->mods != NULL )
                {
                    if( lua_gettop( state ) >= 1 && !lua_isnoneornil( state, 1 ) )
                    {
                        const char* name = luaL_checkstring( state, 1 );
                        context->mods->GetSettings( std::string( name ), values );
                    }
                    else
                    {
                        context->mods->GetSettings( values );
                    }
                }
                lua_newtable( state );
                for( std::size_t i = 0; i < values.size(); ++i )
                {
                    PushSettingValue( state, values[ i ].second );
                    lua_setfield( state, -2, values[ i ].first.c_str() );
                }
                return 1;
            }

            int ApiIsModEnabled( lua_State* state )
            {
                const char* name = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                lua_pushboolean( state,
                    context != NULL && context->mods != NULL &&
                    context->mods->IsModEnabled( name ) ? 1 : 0 );
                return 1;
            }

            int ApiIsHackLoaded( lua_State* state )
            {
                const char* name = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                lua_pushboolean( state,
                    context != NULL && context->mods != NULL &&
                    context->mods->IsHackLoaded( name ) ? 1 : 0 );
                return 1;
            }

            int ApiGetMainMod( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string name = context != NULL && context->mods != NULL
                    ? context->mods->GetMainMod() : std::string();
                if( name.empty() )
                {
                    lua_pushnil( state );
                }
                else
                {
                    lua_pushlstring( state, name.c_str(), name.size() );
                }
                return 1;
            }

            int ApiGetFileName( lua_State* state )
            {
                const std::string path( luaL_checkstring( state, 1 ) );
                const std::size_t slash = path.find_last_of( "/\\" );
                const std::size_t start =
                    slash == std::string::npos ? 0 : slash + 1;
                lua_pushlstring( state, path.c_str() + start,
                                 path.size() - start );
                return 1;
            }

            int ApiGetModName( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string name = context != NULL && context->mods != NULL
                    ? context->mods->GetModName() : std::string();
                lua_pushlstring( state, name.c_str(), name.size() );
                return 1;
            }

            int ApiGetModVersion( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string version = context != NULL && context->mods != NULL
                    ? context->mods->GetModVersion() : std::string();
                lua_pushlstring( state, version.c_str(), version.size() );
                return 1;
            }

            int ApiGetEnabledMods( lua_State* state )
            {
                luaL_checktype( state, 1, LUA_TFUNCTION );
                BridgeContext* context = GetContext( state );
                std::vector< std::string > names;
                if( context != NULL && context->mods != NULL )
                {
                    context->mods->GetEnabledMods( names );
                }
                for( std::size_t i = 0; i < names.size(); ++i )
                {
                    lua_pushvalue( state, 1 );
                    lua_pushlstring( state, names[ i ].c_str(), names[ i ].size() );
                    if( lua_pcall( state, 1, 1, 0 ) != LUA_OK )
                    {
                        return lua_error( state );
                    }
                    if( !CallbackKeepsGoing( state ) )
                    {
                        break;
                    }
                }
                return 0;
            }

            std::string ToDisplayString( lua_State* state, int index )
            {
                // Output() is used for generated file contents as well as
                // text (SHAR Latino's P3D diff handler emits binary P3Ds).
                // Keep the full Lua string length: std::string(text) would
                // stop at the first embedded NUL and truncate the file.
                std::size_t length = 0;
                const char* text = luaL_tolstring( state, index, &length );
                const std::string result = text != NULL
                    ? std::string( text, length )
                    : std::string();
                lua_pop( state, 1 );
                return result;
            }

            int ApiOutput( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string message = ToDisplayString( state, 1 );
                if( context != NULL && context->diagnostics != NULL )
                {
                    context->diagnostics->Output( message );
                }
                return 0;
            }

            int ApiAlert( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string message = ToDisplayString( state, 1 );
                if( context != NULL && context->diagnostics != NULL )
                {
                    context->diagnostics->Alert( message );
                }
                return 0;
            }

            int ApiPause( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                if( context != NULL && context->diagnostics != NULL )
                {
                    context->diagnostics->Pause();
                }
                return 0;
            }

            const MobileModLoader::LuaGameHooks* GetHooks(
                const BridgeContext* context )
            {
                if( context == NULL || context->mods == NULL )
                {
                    return NULL;
                }
                return context->mods->GetGameHooks();
            }

            std::string NormalizedLoosePath( const std::string& raw )
            {
                std::string value;
                value.reserve( raw.size() );
                for( std::size_t i = 0; i < raw.size(); ++i )
                {
                    char c = raw[ i ] == '\\' ? '/' : raw[ i ];
                    if( c >= 'A' && c <= 'Z' )
                    {
                        c = static_cast< char >( c - 'A' + 'a' );
                    }
                    if( c == '/' && !value.empty() &&
                        value[ value.size() - 1 ] == '/' )
                    {
                        continue;
                    }
                    value.push_back( c );
                }
                while( value.size() > 1 &&
                       value[ value.size() - 1 ] == '/' )
                {
                    value.erase( value.size() - 1 );
                }
                return value;
            }

            bool UserWildcardMatch( const char* pattern, const char* text )
            {
                const char* star = NULL;
                const char* starText = NULL;
                while( *text != '\0' )
                {
                    const char p = *pattern;
                    const char t = *text;
                    const char lp = ( p >= 'A' && p <= 'Z' )
                        ? static_cast< char >( p - 'A' + 'a' ) : p;
                    const char lt = ( t >= 'A' && t <= 'Z' )
                        ? static_cast< char >( t - 'A' + 'a' ) : t;
                    if( lp == '?' || lp == lt )
                    {
                        ++pattern;
                        ++text;
                    }
                    else if( lp == '*' )
                    {
                        star = pattern++;
                        starText = text;
                    }
                    else if( star != NULL )
                    {
                        pattern = star + 1;
                        text = ++starText;
                    }
                    else
                    {
                        return false;
                    }
                }
                while( *pattern == '*' )
                {
                    ++pattern;
                }
                return *pattern == '\0';
            }

            int ApiGetPathParent( lua_State* state )
            {
                const std::string path( luaL_checkstring( state, 1 ) );
                const std::size_t slash = path.find_last_of( "/\\" );
                if( slash == std::string::npos )
                {
                    lua_pushliteral( state, "" );
                }
                else
                {
                    lua_pushlstring( state, path.c_str(), slash );
                }
                return 1;
            }

            int ApiComparePaths( lua_State* state )
            {
                const std::string a( luaL_checkstring( state, 1 ) );
                const std::string b( luaL_checkstring( state, 2 ) );
                lua_pushboolean( state,
                    NormalizedLoosePath( a ) == NormalizedLoosePath( b ) ? 1 : 0 );
                return 1;
            }

            int ApiWildcardMatch( lua_State* state )
            {
                const std::string pattern( luaL_checkstring( state, 1 ) );
                const std::string text( luaL_checkstring( state, 2 ) );
                lua_pushboolean( state,
                    UserWildcardMatch( pattern.c_str(), text.c_str() ) ? 1 : 0 );
                return 1;
            }

            int ApiReadFileOffset( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                const int offset = luaL_optinteger( state, 2, 0 );
                const int length = luaL_optinteger( state, 3, -1 );
                BridgeContext* context = GetContext( state );
                std::string contents;
                if( context == NULL || context->files == NULL ||
                    !context->files->ReadFile( path, contents ) )
                {
                    lua_pushnil( state );
                    return 1;
                }
                const std::size_t begin =
                    offset > 0 ? static_cast< std::size_t >( offset ) : 0u;
                if( begin >= contents.size() )
                {
                    lua_pushliteral( state, "" );
                    return 1;
                }
                std::size_t count = contents.size() - begin;
                if( length >= 0 &&
                    static_cast< std::size_t >( length ) < count )
                {
                    count = static_cast< std::size_t >( length );
                }
                lua_pushlstring( state, contents.data() + begin, count );
                return 1;
            }

            int ApiDirectoryRecursiveCreate( lua_State* state )
            {
                // /UserData is owned by the engine save system; mods only
                // need the call to succeed before their save path is used.
                (void)state;
                return 0;
            }

            int ApiIsWriting( lua_State* state )
            {
                lua_pushboolean( state, 0 );
                return 1;
            }

            int ApiIsLegacyOutput( lua_State* state )
            {
                lua_pushboolean( state, 0 );
                return 1;
            }

            int ApiGetLauncherVersion( lua_State* state )
            {
                lua_pushliteral( state, "1.27.1" );
                return 1;
            }

            int ApiIsDemo( lua_State* state )
            {
                lua_pushboolean( state, 0 );
                return 1;
            }

            int ApiConfirm( lua_State* state )
            {
                // Non-blocking port: treat the confirmation as accepted.
                lua_pushboolean( state, 1 );
                return 1;
            }

            int ApiGetModTitle( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const std::string name = context != NULL && context->mods != NULL
                    ? context->mods->GetModName() : std::string();
                lua_pushlstring( state, name.c_str(), name.size() );
                return 1;
            }

            int ApiGetShared( lua_State* state )
            {
                lua_newtable( state );
                return 1;
            }

            int ApiGetCurrentCar( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const std::string value =
                    hooks != NULL && hooks->getCurrentCar != NULL
                        ? hooks->getCurrentCar() : std::string();
                lua_pushlstring( state, value.c_str(), value.size() );
                return 1;
            }

            int ApiGetCurrentSkin( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const std::string value =
                    hooks != NULL && hooks->getCurrentSkin != NULL
                        ? hooks->getCurrentSkin() : std::string();
                lua_pushlstring( state, value.c_str(), value.size() );
                return 1;
            }

            int ApiGetCoins( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getCoins != NULL
                        ? hooks->getCoins() : 0 );
                return 1;
            }

            int ApiGetCurrentLevel( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getCurrentLevel != NULL
                        ? hooks->getCurrentLevel() : 0 );
                return 1;
            }

            int ApiGetCurrentMission( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getCurrentMission != NULL
                        ? hooks->getCurrentMission() : 0 );
                return 1;
            }

            int ApiGetHighestLevelMission( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getHighestLevelMission != NULL
                        ? hooks->getHighestLevelMission() : 0 );
                return 1;
            }

            int ApiGetLevelNumSkinsPurchased( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getLevelNumSkinsPurchased != NULL
                        ? hooks->getLevelNumSkinsPurchased( level ) : 0 );
                return 1;
            }

            int ApiGetLevelNumCarsPurchased( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getLevelNumCarsPurchased != NULL
                        ? hooks->getLevelNumCarsPurchased( level ) : 0 );
                return 1;
            }

            int ApiGetLevelNumGagsCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getLevelNumGagsCompleted != NULL
                        ? hooks->getLevelNumGagsCompleted( level ) : 0 );
                return 1;
            }

            int ApiGetLevelNumWaspsDestroyed( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getLevelNumWaspsDestroyed != NULL
                        ? hooks->getLevelNumWaspsDestroyed( level ) : 0 );
                return 1;
            }

            int ApiIsLevelMissionCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const int mission = static_cast< int >( luaL_checkinteger( state, 2 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelMissionCompleted != NULL &&
                    hooks->isLevelMissionCompleted( level, mission ) ? 1 : 0 );
                return 1;
            }

            int ApiIsLevelFMVUnlocked( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelFMVUnlocked != NULL &&
                    hooks->isLevelFMVUnlocked( level ) ? 1 : 0 );
                return 1;
            }

            int ApiIsLevelBonusMissionCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelBonusMissionCompleted != NULL &&
                    hooks->isLevelBonusMissionCompleted( level ) ? 1 : 0 );
                return 1;
            }

            int ApiIsLevelStreetRaceCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const int race = static_cast< int >( luaL_checkinteger( state, 2 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelStreetRaceCompleted != NULL &&
                    hooks->isLevelStreetRaceCompleted( level, race ) ? 1 : 0 );
                return 1;
            }

            int ApiIsLevelGagCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const int gag = static_cast< int >( luaL_checkinteger( state, 2 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelGagCompleted != NULL &&
                    hooks->isLevelGagCompleted( level, gag ) ? 1 : 0 );
                return 1;
            }

            int ApiIsLevelWagerRaceCompleted( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const int race = static_cast< int >( luaL_checkinteger( state, 2 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelWagerRaceCompleted != NULL &&
                    hooks->isLevelWagerRaceCompleted( level, race ) ? 1 : 0 );
                return 1;
            }

            int ApiGetLevelCount( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                lua_pushinteger( state,
                    hooks != NULL && hooks->getLevelCount != NULL
                        ? hooks->getLevelCount() : 7 );
                return 1;
            }

            int ApiIsLevelCardCollected( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const int card = static_cast< int >( luaL_checkinteger( state, 2 ) );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isLevelCardCollected != NULL &&
                    hooks->isLevelCardCollected( level, card ) ? 1 : 0 );
                return 1;
            }

            int ApiIsPersistentObjectDestroyed( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const char* name = luaL_checkstring( state, 1 );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isPersistentObjectDestroyed != NULL &&
                    hooks->isPersistentObjectDestroyed( name ) ? 1 : 0 );
                return 1;
            }

            int ApiIsRewardUnlocked( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const int level = static_cast< int >( luaL_checkinteger( state, 1 ) );
                const char* name = luaL_checkstring( state, 2 );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isRewardUnlocked != NULL &&
                    hooks->isRewardUnlocked( level, name ) ? 1 : 0 );
                return 1;
            }

            int ApiIsCheatEnabled( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                const char* name = luaL_checkstring( state, 1 );
                lua_pushboolean( state,
                    hooks != NULL && hooks->isCheatEnabled != NULL &&
                    hooks->isCheatEnabled( name ) ? 1 : 0 );
                return 1;
            }

            int ApiGetCustomSaveDataValue( lua_State* state )
            {
                const char* name = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                std::string value;
                if( hooks != NULL && hooks->getCustomSaveDataValue != NULL &&
                    hooks->getCustomSaveDataValue( name, value ) )
                {
                    PushSettingValue( state, value );
                }
                else
                {
                    lua_pushnil( state );
                }
                return 1;
            }

            int ApiSetCustomSaveDataValue( lua_State* state )
            {
                const char* name = luaL_checkstring( state, 1 );
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                std::string value;
                const int type = lua_type( state, 2 );
                if( type == LUA_TBOOLEAN )
                {
                    value = lua_toboolean( state, 2 ) != 0 ? "true" : "false";
                }
                else if( type == LUA_TSTRING || type == LUA_TNUMBER )
                {
                    std::size_t length = 0;
                    const char* text = lua_tolstring( state, 2, &length );
                    if( text != NULL )
                    {
                        value.assign( text, length );
                    }
                }
                if( hooks != NULL && hooks->setCustomSaveDataValue != NULL )
                {
                    hooks->setCustomSaveDataValue( name, value );
                }
                return 0;
            }

            int ApiGetCustomSaveDataValues( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                std::vector< std::pair< std::string, std::string > > values;
                if( hooks != NULL && hooks->getCustomSaveDataValues != NULL )
                {
                    hooks->getCustomSaveDataValues( values );
                }
                lua_newtable( state );
                for( std::size_t i = 0; i < values.size(); ++i )
                {
                    PushSettingValue( state, values[ i ].second );
                    lua_setfield( state, -2, values[ i ].first.c_str() );
                }
                return 1;
            }

            int ApiGetModsWithCustomSaveData( lua_State* state )
            {
                BridgeContext* context = GetContext( state );
                const MobileModLoader::LuaGameHooks* hooks = GetHooks( context );
                std::vector< std::string > names;
                if( hooks != NULL && hooks->getModsWithCustomSaveData != NULL )
                {
                    hooks->getModsWithCustomSaveData( names );
                }
                lua_newtable( state );
                for( std::size_t i = 0; i < names.size(); ++i )
                {
                    lua_pushlstring( state, names[ i ].c_str(), names[ i ].size() );
                    lua_rawseti( state, -2, static_cast< lua_Integer >( i + 1 ) );
                }
                return 1;
            }

            void InstallApiGlobals( lua_State* state );

            // Standard Lua os.exit() terminates the whole process. On Android
            // a path handler runs while the loader holds its Lua-host mutex on
            // RAD's drive thread, so libc exit() also deadlocks in static
            // destructors (FCM's ValidateGameLua option froze the game on a
            // black screen). A mod script may also override launcher globals
            // (FCM validation replaces Output/GetPath before calling exit).
            // Neutralise it: restore the launcher API and let initialization
            // continue so validation finishes and the game reaches the menu.
            int ApiOsExit( lua_State* state )
            {
                Log::Info( "[MobileModLoader] Lua os.exit() neutralizado en Android" );
                InstallApiGlobals( state );
                // A validation run (e.g. FCM ValidateGameLua) loads Game.lua
                // with Output/GetPath replaced, leaving the global Game table
                // populated with closures bound to its temporary output table.
                // The script continues after os.exit() and reloads Game.lua,
                // whose "Game = Game or {}" would keep those stale closures
                // (Game.Not/Game.EndIf). Drop the table so it starts fresh.
                lua_pushnil( state );
                lua_setglobal( state, "Game" );
                return 0;
            }

            struct ApiEntry
            {
                const char* name;
                lua_CFunction function;
            };

            const ApiEntry kApi[] =
            {
                { "ReadFile", &ApiReadFile },
                { "Exists", &ApiExists },
                { "DirectoryGetEntries", &ApiDirectoryGetEntries },
                { "GetFileExtension", &ApiGetFileExtension },
                { "FixSlashes", &ApiFixSlashes },
                { "RemoveFileExtension", &ApiRemoveFileExtension },
                { "GetPath", &ApiGetPath },
                { "GetModPath", &ApiGetModPath },
                { "GetModName", &ApiGetModName },
                { "GetMainMod", &ApiGetMainMod },
                { "GetFileName", &ApiGetFileName },
                { "GetGameLanguage", &ApiGetGameLanguage },
                { "GetTime", &ApiGetTime },
                { "IsTesting", &ApiIsTesting },
                { "dofile", &ApiDofile },
                { "loadfile", &ApiLoadfile },
                { "GetSetting", &ApiGetSetting },
                { "GetSettings", &ApiGetSettings },
                { "IsModEnabled", &ApiIsModEnabled },
                { "IsHackLoaded", &ApiIsHackLoaded },
                { "GetModVersion", &ApiGetModVersion },
                { "GetEnabledMods", &ApiGetEnabledMods },
                { "GetPathParent", &ApiGetPathParent },
                { "ComparePaths", &ApiComparePaths },
                { "WildcardMatch", &ApiWildcardMatch },
                { "ReadFileOffset", &ApiReadFileOffset },
                { "DirectoryRecursiveCreate", &ApiDirectoryRecursiveCreate },
                { "IsWriting", &ApiIsWriting },
                { "IsLegacyOutput", &ApiIsLegacyOutput },
                { "GetLauncherVersion", &ApiGetLauncherVersion },
                { "IsDemo", &ApiIsDemo },
                { "Confirm", &ApiConfirm },
                { "GetModTitle", &ApiGetModTitle },
                { "GetShared", &ApiGetShared },
                { "GetCurrentCar", &ApiGetCurrentCar },
                { "GetCurrentSkin", &ApiGetCurrentSkin },
                { "GetCoins", &ApiGetCoins },
                { "GetCurrentLevel", &ApiGetCurrentLevel },
                { "GetCurrentMission", &ApiGetCurrentMission },
                { "GetHighestLevelMission", &ApiGetHighestLevelMission },
                { "GetLevelNumSkinsPurchased", &ApiGetLevelNumSkinsPurchased },
                { "GetLevelNumCarsPurchased", &ApiGetLevelNumCarsPurchased },
                { "GetLevelNumGagsCompleted", &ApiGetLevelNumGagsCompleted },
                { "GetLevelNumWaspsDestroyed", &ApiGetLevelNumWaspsDestroyed },
                { "IsLevelMissionCompleted", &ApiIsLevelMissionCompleted },
                { "IsLevelFMVUnlocked", &ApiIsLevelFMVUnlocked },
                { "IsLevelBonusMissionCompleted", &ApiIsLevelBonusMissionCompleted },
                { "IsLevelStreetRaceCompleted", &ApiIsLevelStreetRaceCompleted },
                { "IsLevelGagCompleted", &ApiIsLevelGagCompleted },
                { "IsLevelWagerRaceCompleted", &ApiIsLevelWagerRaceCompleted },
                { "GetLevelCount", &ApiGetLevelCount },
                { "IsLevelCardCollected", &ApiIsLevelCardCollected },
                { "IsPersistentObjectDestroyed", &ApiIsPersistentObjectDestroyed },
                { "IsRewardUnlocked", &ApiIsRewardUnlocked },
                { "IsCheatEnabled", &ApiIsCheatEnabled },
                { "GetCustomSaveDataValue", &ApiGetCustomSaveDataValue },
                { "SetCustomSaveDataValue", &ApiSetCustomSaveDataValue },
                { "GetCustomSaveDataValues", &ApiGetCustomSaveDataValues },
                { "GetModsWithCustomSaveData", &ApiGetModsWithCustomSaveData },
                { "Output", &ApiOutput },
                { "Alert", &ApiAlert },
                { "Pause", &ApiPause }
            };

            void InstallApiGlobals( lua_State* state )
            {
                for( std::size_t i = 0; i < sizeof( kApi ) / sizeof( kApi[ 0 ] ); ++i )
                {
                    lua_pushcfunction( state, kApi[ i ].function );
                    lua_setglobal( state, kApi[ i ].name );
                }
                lua_getglobal( state, "os" );
                if( lua_istable( state, -1 ) )
                {
                    lua_pushcfunction( state, &ApiOsExit );
                    lua_setfield( state, -2, "exit" );
                }
                lua_pop( state, 1 );
            }
        }

        bool RegisterLauncherAPI( LuaState& state, const LuaFileSystem& files,
                                  const LuaModContext& mods,
                                  LuaDiagnostics& diagnostics )
        {
            lua_State* lua = state.GetInternalState();
            if( lua == NULL )
            {
                return false;
            }

            BridgeContext* context = static_cast< BridgeContext* >(
                lua_newuserdata( lua, sizeof( BridgeContext ) ) );
            context->files = &files;
            context->mods = &mods;
            context->diagnostics = &diagnostics;
            lua_setfield( lua, LUA_REGISTRYINDEX, kBridgeRegistryKey );

            InstallApiGlobals( lua );
            return true;
        }
    }
}
