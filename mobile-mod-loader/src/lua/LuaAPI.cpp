#include "LuaAPI.h"

#include "LuaState.h"

extern "C"
{
#include "lua.h"
#include "lauxlib.h"
}

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            const char* const kStateRegistryKey = "MML_LuaState";
        }

        LuaCall::LuaCall( lua_State* state )
            : m_State( state ), m_Results( 0 )
        {
        }

        int LuaCall::ArgumentCount() const
        {
            return m_State != NULL ? lua_gettop( m_State ) : 0;
        }

        bool LuaCall::IsNumber( int index ) const
        {
            return m_State != NULL && lua_isnumber( m_State, index ) != 0;
        }

        bool LuaCall::IsString( int index ) const
        {
            return m_State != NULL && lua_isstring( m_State, index ) != 0;
        }

        double LuaCall::GetNumber( int index ) const
        {
            return m_State != NULL ? lua_tonumber( m_State, index ) : 0.0;
        }

        std::string LuaCall::GetString( int index ) const
        {
            if( m_State == NULL )
            {
                return std::string();
            }
            const char* value = lua_tostring( m_State, index );
            return value != NULL ? std::string( value ) : std::string();
        }

        bool LuaCall::GetBoolean( int index ) const
        {
            return m_State != NULL && lua_toboolean( m_State, index ) != 0;
        }

        void LuaCall::PushNumber( double value )
        {
            if( m_State == NULL )
            {
                return;
            }
            lua_pushnumber( m_State, static_cast< lua_Number >( value ) );
            ++m_Results;
        }

        void LuaCall::PushString( const std::string& value )
        {
            if( m_State == NULL )
            {
                return;
            }
            lua_pushlstring( m_State, value.c_str(), value.size() );
            ++m_Results;
        }

        void LuaCall::PushBoolean( bool value )
        {
            if( m_State == NULL )
            {
                return;
            }
            lua_pushboolean( m_State, value ? 1 : 0 );
            ++m_Results;
        }

        void LuaCall::PushNil()
        {
            if( m_State == NULL )
            {
                return;
            }
            lua_pushnil( m_State );
            ++m_Results;
        }

        int LuaCall::ResultCount() const
        {
            return m_Results;
        }

        int LuaAPI::Trampoline( lua_State* state )
        {
            lua_getfield( state, LUA_REGISTRYINDEX, kStateRegistryKey );
            LuaState* owner = static_cast< LuaState* >( lua_touserdata( state, -1 ) );
            lua_pop( state, 1 );

            const char* name = lua_tostring( state, lua_upvalueindex( 1 ) );
            LuaFunction function = ( owner != NULL && name != NULL )
                ? owner->FindFunction( name )
                : NULL;
            if( function == NULL )
            {
                lua_pushliteral( state, "unregistered Lua function" );
                return lua_error( state );
            }

            LuaCall call( state );
            function( call );
            return call.ResultCount();
        }

        bool LuaAPI::RegisterFunction( LuaState& state,
                                       const std::string& name,
                                       LuaFunction function )
        {
            if( name.empty() || name.find( '\0' ) != std::string::npos ||
                function == NULL )
            {
                return false;
            }
            if( state.m_State == NULL )
            {
                return false;
            }

            state.m_Functions[ name ] = function;
            lua_pushlstring( state.m_State, name.c_str(), name.size() );
            lua_pushcclosure( state.m_State, &LuaAPI::Trampoline, 1 );
            lua_setglobal( state.m_State, name.c_str() );
            return true;
        }
    }
}
