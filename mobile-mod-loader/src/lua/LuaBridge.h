#ifndef MOBILE_MOD_LOADER_LUA_BRIDGE_H
#define MOBILE_MOD_LOADER_LUA_BRIDGE_H

//=============================================================================
// Launcher Lua API bridge (v0.2 subset)
//
// Registers the subset of the launcher API authorized for this stage:
// file/path queries, mod settings and state, the active game language and
// diagnostics. Game ("Game.*") and AdditionalFiles are NOT provided.
// Redirect is registered separately by the path-handler host.
//
// The bridge depends only on the abstract interfaces below, so it can be
// tested without mods and wired to the VFS/ModManager later.
//=============================================================================

#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    struct LuaGameHooks;

    namespace Lua
    {
        class LuaState;

        // File access. Paths use '/' and implementations must restrict access
        // to authorized roots.
        class LuaFileSystem
        {
        public:
            virtual ~LuaFileSystem() {}

            // fileOnly/directoryOnly false = either.
            virtual bool Exists( const std::string& path, bool fileOnly,
                                 bool directoryOnly ) const = 0;
            virtual bool ReadFile( const std::string& path,
                                   std::string& contents ) const = 0;
            virtual bool GetDirectoryEntries(
                const std::string& path,
                std::vector< std::pair< std::string, bool > >& entries ) const = 0;
        };

        // Mod state seen by the scripts.
        class LuaModContext
        {
        public:
            virtual ~LuaModContext() {}

            virtual std::string GetModName() const = 0;
            // InternalName/namespace of the enabled Main=1 mod, or empty.
            virtual std::string GetMainMod() const { return std::string(); }
            virtual std::string GetModPath() const = 0;
            virtual std::string GetModVersion() const = 0;
            virtual std::string GetPath() const = 0;
            // Active game language code ("E", "F", "G" or "S"), matching the
            // engine's current text language.
            virtual std::string GetGameLanguage() const = 0;
            virtual bool GetSetting( const std::string& name,
                                     std::string& value ) const = 0;
            virtual void GetSettings(
                std::vector< std::pair< std::string, std::string > >& values ) const = 0;
            // Named form used by launcher scripts: GetSettings("FrameLimiter")
            // returns that mod/hack's settings table. Defaults to the current
            // mod for contexts that do not distinguish names.
            virtual void GetSettings(
                const std::string& name,
                std::vector< std::pair< std::string, std::string > >& values ) const
            {
                (void)name;
                GetSettings( values );
            }
            virtual bool IsModEnabled( const std::string& name ) const = 0;
            virtual bool IsHackLoaded( const std::string& name ) const = 0;
            virtual void GetEnabledMods( std::vector< std::string >& names ) const = 0;
            // Optional engine-backed callbacks for game-state Lua APIs.
            virtual const MobileModLoader::LuaGameHooks* GetGameHooks() const
            {
                return NULL;
            }
        };

        // Output/Alert/Pause. The Android port has no blocking message box, so
        // implementations decide what Alert and Pause mean.
        class LuaDiagnostics
        {
        public:
            virtual ~LuaDiagnostics() {}

            virtual void Output( const std::string& message ) = 0;
            virtual void Alert( const std::string& message ) = 0;
            virtual void Pause() = 0;
        };

        // Registers the API into `state`. The three objects must outlive it.
        bool RegisterLauncherAPI( LuaState& state, const LuaFileSystem& files,
                                  const LuaModContext& mods,
                                  LuaDiagnostics& diagnostics );
    }
}

#endif // MOBILE_MOD_LOADER_LUA_BRIDGE_H
