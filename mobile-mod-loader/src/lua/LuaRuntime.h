#ifndef MOBILE_MOD_LOADER_LUA_RUNTIME_H
#define MOBILE_MOD_LOADER_LUA_RUNTIME_H

//=============================================================================
// Lua runtime
//
// Owns the Lua states of the process. States are created through the runtime
// and stay valid until ReleaseState() or Shutdown(); Shutdown() is also
// called by the destructor.
//=============================================================================

#include <memory>
#include <vector>

namespace MobileModLoader
{
    namespace Lua
    {
        class LuaState;

        class LuaRuntime
        {
        public:
            static LuaRuntime& GetInstance();

            // Creates a state owned by the runtime. Returns NULL when Lua
            // cannot allocate it.
            LuaState* CreateState();

            // Destroys a state previously returned by CreateState().
            // Returns false when it is not owned by the runtime.
            bool ReleaseState( LuaState* state );

            // Destroys every state. The runtime can be reused afterwards.
            void Shutdown();

            std::size_t GetStateCount() const;

            static const char* GetVersion();

        private:
            LuaRuntime();
            ~LuaRuntime();

            LuaRuntime( const LuaRuntime& );
            LuaRuntime& operator=( const LuaRuntime& );

            std::vector< std::unique_ptr< LuaState > > m_States;
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_RUNTIME_H
