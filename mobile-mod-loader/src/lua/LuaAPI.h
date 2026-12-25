#ifndef MOBILE_MOD_LOADER_LUA_API_H
#define MOBILE_MOD_LOADER_LUA_API_H

//=============================================================================
// Lua API bridge
//
// Keeps the Lua C headers out of the rest of the project: callbacks receive a
// LuaCall that wraps the interpreter stack. Only the functions registered
// here are available to scripts; no launcher or game API is provided.
//=============================================================================

#include <string>

struct lua_State;

namespace MobileModLoader
{
    namespace Lua
    {
        class LuaState;

        // One invocation of a C++ function from Lua.
        class LuaCall
        {
        public:
            explicit LuaCall( lua_State* state );

            // Arguments (1-based, like the Lua C API).
            int ArgumentCount() const;
            bool IsNumber( int index ) const;
            bool IsString( int index ) const;
            double GetNumber( int index ) const;
            std::string GetString( int index ) const;
            bool GetBoolean( int index ) const;

            // Results.
            void PushNumber( double value );
            void PushString( const std::string& value );
            void PushBoolean( bool value );
            void PushNil();

            int ResultCount() const;

        private:
            LuaCall( const LuaCall& );
            LuaCall& operator=( const LuaCall& );

            lua_State* m_State;
            int m_Results;
        };

        // Signature of a function implemented in C++ and exposed to Lua.
        typedef void ( *LuaFunction )( LuaCall& call );

        class LuaAPI
        {
        public:
            // Registers `function` as the global `name` of `state`.
            // Returns false when the state is invalid.
            static bool RegisterFunction( LuaState& state,
                                          const std::string& name,
                                          LuaFunction function );

        private:
            static int Trampoline( lua_State* state );
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_API_H
