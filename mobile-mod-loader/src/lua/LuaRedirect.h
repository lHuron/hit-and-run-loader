#ifndef MOBILE_MOD_LOADER_LUA_REDIRECT_H
#define MOBILE_MOD_LOADER_LUA_REDIRECT_H

//=============================================================================
// Redirect + PathHandlers (v0.1)
//
// ModRedirectMap merges the [PathRedirections] and [PathHandlers] sections of
// every enabled mod's CustomFiles.ini, respecting load priority and detecting
// recursive redirections.
//
// RunPathHandler executes one handler script with the existing Lua runtime and
// returns the path passed to Redirect(). It does not touch saved games.
//=============================================================================

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    class BaseGameFileSystem;
    class IniFile;
    class VfsSnapshot;

    namespace Lua
    {
        class LuaDiagnostics;
        class LuaFileSystem;
        class LuaState;

        struct ModRedirectConfig
        {
            ModRedirectConfig() : priority( 0 ) {}

            std::string modFileName;
            int priority; // higher wins
            std::vector< std::pair< std::string, std::string > > redirects;
            std::vector< std::pair< std::string, std::string > > handlers;
        };

        struct RedirectResolution
        {
            RedirectResolution()
                : type( None ), cyclic( false ), priority( 0 )
            {
            }

            enum Type
            {
                None,
                Redirect,
                Handler
            };

            Type type;
            std::string target;     // redirect destination or handler script
            std::string modFileName; // owner of the handler
            bool cyclic;
            int priority;
        };

        // Reads [PathRedirections] and [PathHandlers] from a CustomFiles.ini.
        // Returns false when the mod declares none.
        bool LoadRedirectConfig( const IniFile& ini,
                                 const std::string& modFileName,
                                 int priority, ModRedirectConfig& config );

        class ModRedirectMap
        {
        public:
            void Clear();

            // Configs are added in load order. Resolution orders them by
            // `priority` (higher wins); equal priorities are tie-broken by
            // load order (the later mod wins).
            void Add( const ModRedirectConfig& config );

            // Resolves a requested path:
            //  1. exact [PathRedirections] entries (highest priority first),
            //     followed with cycle protection;
            //  2. wildcard [PathHandlers] entries (highest priority first).
            // Invalid destinations are skipped so a broken entry cannot shadow
            // a valid one. Paths under /UserData/ are never resolved.
            RedirectResolution Resolve( const std::string& requestedPath ) const;

            // Case-insensitive wildcard match ('*' and '?') on '/'-separated
            // paths. Exposed for tests.
            static bool Matches( const std::string& pattern, const std::string& path );
            static std::string NormalizePath( const std::string& path );

            // A redirect destination: relative game path, or an absolute
            // /Mods/<mod>/... or /GameData/... virtual path. Rejects control
            // characters, drive letters/URL schemes (':'), '..' traversal and
            // /UserData/.
            static bool IsAllowedTarget( const std::string& path );

            // A handler script: relative to the mod root (no leading
            // separator, no '..', no /UserData/).
            static bool IsAllowedHandlerScript( const std::string& script );

        private:
            std::vector< ModRedirectConfig > m_Configs;
        };

        // Registers Redirect(path) into the state, storing the last value in
        // `target`. The caller must also have registered the launcher API
        // (GetPath, ...) for the script.
        bool RegisterRedirect( LuaState& state, std::string& target );

        // Loads `script` from the mod's namespace (/Mods/<mod>/<script>) and
        // runs it. On success `redirectedPath` is the Redirect() value (empty
        // when the script did not redirect).
        bool RunPathHandler( LuaState& state, const LuaFileSystem& files,
                             const std::string& modFileName,
                             const std::string& script,
                             std::string& redirectedPath,
                             std::string& error );

        // Runs handler scripts with one persistent Lua state per mod, so
        // script-owned globals survive between invocations. This is what makes
        // FCM's `Level` global work: SetLevel.lua assigns it when the level
        // terra file is opened and HandleCars.lua / HandleLevels.lua read it
        // later. Execution is serialized. The state is recreated when the VFS
        // snapshot changes.
        class PathHandlerHost
        {
        public:
            // 0 disables the limit (not recommended). 50M matches the RAD
            // integration budget: large map/zone P3D handlers need several
            // million instructions, while runaway loops still stop.
            explicit PathHandlerHost(
                LuaDiagnostics* diagnostics = NULL,
                unsigned long long instructionLimit = 50000000ULL,
                const std::shared_ptr< BaseGameFileSystem >& baseFiles =
                    std::shared_ptr< BaseGameFileSystem >() );
            ~PathHandlerHost();

            void SetInstructionLimit( unsigned long long limit );

            // Drops every per-mod state (used on shutdown and by tests).
            void Reset();

            // Runs the handler script. `output` receives everything written
            // with Output() during the script (launcher path handlers emit
            // the replacement file contents that way); `hasOutput` is true
            // when Output() was called at least once. Both are optional.
            bool Run( const std::shared_ptr< const VfsSnapshot >& snapshot,
                      const std::string& modFileName,
                      const std::string& script,
                      const std::string& requestedPath,
                      std::string& redirectedPath,
                      std::string& error,
                      std::string* output = NULL,
                      bool* hasOutput = NULL );

        private:
            struct State;

            PathHandlerHost( const PathHandlerHost& );
            PathHandlerHost& operator=( const PathHandlerHost& );

            void RunInitScript( struct State& entry, const std::string& modFileName );

            std::mutex m_Mutex;
            std::map< std::string, std::shared_ptr< State > > m_States;
            LuaDiagnostics* m_Diagnostics;
            unsigned long long m_InstructionLimit;
            std::shared_ptr< BaseGameFileSystem > m_BaseFiles;
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_REDIRECT_H
