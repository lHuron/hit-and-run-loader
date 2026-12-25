#include "LuaRuntime.h"

#include "LuaState.h"

#include <new>
#include <utility>

namespace MobileModLoader
{
    namespace Lua
    {
        LuaRuntime& LuaRuntime::GetInstance()
        {
            static LuaRuntime instance;
            return instance;
        }

        LuaRuntime::LuaRuntime()
        {
        }

        LuaRuntime::~LuaRuntime()
        {
            Shutdown();
        }

        LuaState* LuaRuntime::CreateState()
        {
            std::unique_ptr< LuaState > state( new ( std::nothrow ) LuaState() );
            if( !state || !state->IsValid() )
            {
                return NULL;
            }
            m_States.push_back( std::move( state ) );
            return m_States.back().get();
        }

        bool LuaRuntime::ReleaseState( LuaState* state )
        {
            if( state == NULL )
            {
                return false;
            }
            for( std::vector< std::unique_ptr< LuaState > >::iterator it =
                     m_States.begin(); it != m_States.end(); ++it )
            {
                if( it->get() == state )
                {
                    m_States.erase( it );
                    return true;
                }
            }
            return false;
        }

        void LuaRuntime::Shutdown()
        {
            m_States.clear();
        }

        std::size_t LuaRuntime::GetStateCount() const
        {
            return m_States.size();
        }

        const char* LuaRuntime::GetVersion()
        {
            return LuaState::GetVersion();
        }
    }
}
