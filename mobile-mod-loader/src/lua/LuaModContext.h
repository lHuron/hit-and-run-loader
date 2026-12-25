#ifndef MOBILE_MOD_LOADER_LUA_MOD_CONTEXT_H
#define MOBILE_MOD_LOADER_LUA_MOD_CONTEXT_H

//=============================================================================
// Mod state and diagnostics for the Lua bridge, backed by ModManager,
// ModConfiguration and HackRegistry.
//
// Known differences with the launcher:
//  - GetSetting() reads the per-mod values stored by the user plus the
//    defaults declared in Meta.ini; a mod without settings has none.
//  - Alert() and Pause() cannot block the game thread on Android: they are
//    logged and Pause() returns immediately.
//=============================================================================

#include "LuaBridge.h"

namespace MobileModLoader
{
    class ModConfiguration;

    namespace Lua
    {
        class MmlLuaModContext : public LuaModContext
        {
        public:
            // `configuration` may point to a test store; NULL uses the
            // process-wide ModConfiguration.
            explicit MmlLuaModContext(
                const std::string& modFileName = std::string(),
                const std::string& currentPath = std::string(),
                const ::MobileModLoader::ModConfiguration* configuration = NULL );

            std::string GetModName() const;
            std::string GetMainMod() const;
            std::string GetModPath() const;
            std::string GetModVersion() const;
            std::string GetPath() const;
            // Updates the path GetPath() returns. The handler host reuses one
            // context (and one Lua state) across invocations, so the current
            // request path changes between runs.
            void SetCurrentPath( const std::string& currentPath );
            std::string GetGameLanguage() const;
            bool GetSetting( const std::string& name,
                             std::string& value ) const;
            void GetSettings(
                std::vector< std::pair< std::string, std::string > >& values ) const;
            void GetSettings(
                const std::string& name,
                std::vector< std::pair< std::string, std::string > >& values ) const;
            bool IsModEnabled( const std::string& name ) const;
            bool IsHackLoaded( const std::string& name ) const;
            void GetEnabledMods( std::vector< std::string >& names ) const;
            const MobileModLoader::LuaGameHooks* GetGameHooks() const;

        private:
            std::string m_ModFileName;
            std::string m_CurrentPath;
            const ModConfiguration* m_Configuration;
        };

        class DefaultLuaDiagnostics : public LuaDiagnostics
        {
        public:
            void Output( const std::string& message );
            void Alert( const std::string& message );
            void Pause();
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_MOD_CONTEXT_H
