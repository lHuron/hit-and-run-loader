#include "LuaState.h"

#include "LuaAPI.h"

extern "C"
{
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"
}

#include <cstddef>
#include <fstream>
#include <iterator>
#include <new>

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            int Traceback( lua_State* state )
            {
                const char* message = lua_tostring( state, 1 );
                if( message == NULL && !lua_isnoneornil( state, 1 ) &&
                    luaL_callmeta( state, 1, "__tostring" ) &&
                    lua_type( state, -1 ) == LUA_TSTRING )
                {
                    message = lua_tostring( state, -1 );
                    lua_remove( state, 1 );
                }
                if( message == NULL )
                {
                    message = "(error object is not a string)";
                }
                luaL_traceback( state, state, message, 1 );
                return 1;
            }

            std::string PopError( lua_State* state )
            {
                const char* message = lua_tostring( state, -1 );
                const std::string error =
                    message != NULL ? std::string( message )
                                    : std::string( "unknown Lua error" );
                lua_pop( state, 1 );
                return error;
            }

            // The count hook runs every kHookInstructions VM instructions, so
            // the limit has this granularity. Small enough for handlers.
            const int kHookInstructions = 100;
        }

        LuaState::LuaState()
            : m_State( luaL_newstate() ),
              m_InstructionLimit( 0 ),
              m_InstructionCount( 0 )
        {
            if( m_State != NULL )
            {
                luaL_openlibs( m_State );
                lua_pushlightuserdata( m_State, this );
                lua_setfield( m_State, LUA_REGISTRYINDEX, "MML_LuaState" );
            }
        }

        LuaState::~LuaState()
        {
            if( m_State != NULL )
            {
                lua_close( m_State );
                m_State = NULL;
            }
        }

        bool LuaState::IsValid() const
        {
            return m_State != NULL;
        }

        bool LuaState::Execute( const std::string& code, std::string& error )
        {
            return ExecuteChunk( code, "chunk", error );
        }

        bool LuaState::ExecuteFile( const std::string& path, std::string& error )
        {
            error.clear();
            std::ifstream file( path.c_str(), std::ios::in | std::ios::binary );
            if( !file.is_open() )
            {
                error = "cannot open Lua script: " + path;
                return false;
            }
            const std::string code(
                ( std::istreambuf_iterator< char >( file ) ),
                std::istreambuf_iterator< char >() );
            return ExecuteChunk( code, "@" + path, error );
        }

        bool LuaState::RegisterFunction( const std::string& name,
                                         LuaFunction function )
        {
            return LuaAPI::RegisterFunction( *this, name, function );
        }

        void LuaState::SetInstructionLimit( unsigned long long limit )
        {
            m_InstructionLimit = limit;
        }

        void LuaState::InstructionHook( lua_State* state, lua_Debug* debug )
        {
            (void)debug;
            lua_getfield( state, LUA_REGISTRYINDEX, "MML_LuaState" );
            LuaState* self =
                static_cast< LuaState* >( lua_touserdata( state, -1 ) );
            lua_pop( state, 1 );
            if( self == NULL || self->m_InstructionLimit == 0 )
            {
                return;
            }

            self->m_InstructionCount += static_cast< unsigned long long >(
                kHookInstructions );
            if( self->m_InstructionCount > self->m_InstructionLimit )
            {
                // Remove the hook first: the traceback handler that pcall
                // runs must be able to report the error.
                lua_sethook( state, NULL, 0, 0 );
                luaL_error( state, "instruction limit exceeded" );
            }
        }

        std::size_t LuaState::GetMemoryUsage() const
        {
            if( m_State == NULL )
            {
                return 0;
            }
            const int kilobytes = lua_gc( m_State, LUA_GCCOUNT, 0 );
            const int bytes = lua_gc( m_State, LUA_GCCOUNTB, 0 );
            return static_cast< std::size_t >( kilobytes ) * 1024u +
                   static_cast< std::size_t >( bytes );
        }

        const char* LuaState::GetVersion()
        {
            return LUA_RELEASE;
        }

        lua_State* LuaState::GetInternalState() const
        {
            return m_State;
        }

        bool LuaState::ExecuteChunk( const std::string& code,
                                     const std::string& name,
                                     std::string& error )
        {
            error.clear();
            if( m_State == NULL )
            {
                error = "invalid Lua state";
                return false;
            }

            const int top = lua_gettop( m_State );
            lua_pushcfunction( m_State, &Traceback );
            const int handler = lua_gettop( m_State );

            if( luaL_loadbuffer( m_State, code.data(), code.size(), name.c_str() ) !=
                LUA_OK )
            {
                error = PopError( m_State );
                lua_settop( m_State, top );
                return false;
            }

            m_InstructionCount = 0;
            if( m_InstructionLimit > 0 )
            {
                lua_sethook( m_State, &LuaState::InstructionHook,
                             LUA_MASKCOUNT, kHookInstructions );
            }

            const int status = lua_pcall( m_State, 0, LUA_MULTRET, handler );
            if( m_InstructionLimit > 0 )
            {
                lua_sethook( m_State, NULL, 0, 0 );
            }
            if( status != LUA_OK )
            {
                error = PopError( m_State );
                lua_settop( m_State, top );
                return false;
            }
            lua_settop( m_State, top );
            return true;
        }

        LuaFunction LuaState::FindFunction( const std::string& name ) const
        {
            const std::map< std::string, LuaFunction >::const_iterator it =
                m_Functions.find( name );
            return it != m_Functions.end() ? it->second : NULL;
        }
    }
}
