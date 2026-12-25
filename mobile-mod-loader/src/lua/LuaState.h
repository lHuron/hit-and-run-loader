#ifndef MOBILE_MOD_LOADER_LUA_STATE_H
#define MOBILE_MOD_LOADER_LUA_STATE_H

//=============================================================================
// Lua state
//
// Owns exactly one lua_State. Non-copyable; the destructor closes the state
// once. Execution never leaves the stack dirty and reports errors as text
// instead of aborting.
//=============================================================================

#include <map>
#include <string>

struct lua_State;
struct lua_Debug;

namespace MobileModLoader
{
    namespace Lua
    {
        class LuaAPI;
        class LuaCall;
        typedef void ( *LuaFunction )( LuaCall& call );

        class LuaState
        {
        public:
            LuaState();
            ~LuaState();

            bool IsValid() const;

            // Runs a chunk. On failure returns false and fills `error`
            // (syntax or runtime error, with traceback when available).
            bool Execute( const std::string& code, std::string& error );

            // Aborts execution after `limit` virtual-machine instructions
            // (0 = unlimited, the default). The limit is per Execute() call
            // and produces a regular Lua error, so pcall keeps working.
            void SetInstructionLimit( unsigned long long limit );

            // Reads and runs a script file.
            bool ExecuteFile( const std::string& path, std::string& error );

            bool RegisterFunction( const std::string& name, LuaFunction function );

            // Approximate memory used by this state, in bytes (Lua GC count).
            std::size_t GetMemoryUsage() const;

            // Raw handle for the internal bridge (LuaBridge.cpp). Returns NULL
            // when the state is invalid. Not part of the game-facing API.
            lua_State* GetInternalState() const;

            static const char* GetVersion();

        private:
            friend class LuaAPI;

            LuaState( const LuaState& );
            LuaState& operator=( const LuaState& );

            bool ExecuteChunk( const std::string& code, const std::string& name,
                               std::string& error );
            LuaFunction FindFunction( const std::string& name ) const;

            static void InstructionHook( lua_State* state, lua_Debug* debug );

            lua_State* m_State;
            std::map< std::string, LuaFunction > m_Functions;
            unsigned long long m_InstructionLimit;
            unsigned long long m_InstructionCount;
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_STATE_H
