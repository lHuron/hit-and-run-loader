#include "LuaRedirect.h"

#include "LuaFileSystem.h"
#include "LuaModContext.h"
#include "LuaState.h"
#include "Log.h"
#include "metadata/IniFile.h"
#include "settings/ModConfiguration.h"
#include "util/PathUtils.h"
#include "vfs/BaseGameFiles.h"
#include "vfs/VfsSnapshot.h"

extern "C"
{
#include "lua.h"
#include "lauxlib.h"
}

#include <algorithm>
#include <set>
#include <vector>

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            const char* const kRedirectRegistryKey = "MML_LuaRedirect";

            struct OrderedConfig
            {
                const ModRedirectConfig* config;
                std::size_t index;
            };

            // Higher priority first; on equal priority the mod loaded later
            // wins (same rule as the VFS combined view).
            bool PriorityFirst( const OrderedConfig& a, const OrderedConfig& b )
            {
                if( a.config->priority != b.config->priority )
                {
                    return a.config->priority > b.config->priority;
                }
                return a.index > b.index;
            }

            bool HasControlOrScheme( const std::string& value )
            {
                for( std::size_t i = 0; i < value.size(); ++i )
                {
                    const unsigned char c =
                        static_cast< unsigned char >( value[ i ] );
                    if( c < 0x20 || c == 0x7f || value[ i ] == ':' )
                    {
                        return true;
                    }
                }
                return false;
            }

            bool IsUserDataPath( const std::string& normalized )
            {
                const std::string lowered = PathUtils::ToLowerAscii( normalized );
                return lowered == "userdata" ||
                       lowered.compare( 0, 9, "userdata/" ) == 0;
            }

            bool WildcardMatch( const char* pattern, const char* text )
            {
                const char* star = NULL;
                const char* starText = NULL;
                while( *text != '\0' )
                {
                    if( *pattern == '?' || *pattern == *text )
                    {
                        ++pattern;
                        ++text;
                    }
                    else if( *pattern == '*' )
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

            int ApiRedirect( lua_State* state )
            {
                const char* path = luaL_checkstring( state, 1 );
                if( !ModRedirectMap::IsAllowedTarget( path ) )
                {
                    return luaL_error( state, "Redirect: invalid destination '%s'",
                                       path );
                }
                lua_getfield( state, LUA_REGISTRYINDEX, kRedirectRegistryKey );
                std::string* target =
                    static_cast< std::string* >( lua_touserdata( state, -1 ) );
                if( target != NULL )
                {
                    *target = path;
                }
                lua_pop( state, 1 );
                return 0;
            }
        }

        bool LoadRedirectConfig( const IniFile& ini,
                                 const std::string& modFileName,
                                 int priority, ModRedirectConfig& config )
        {
            config = ModRedirectConfig();
            config.modFileName = modFileName;
            config.priority = priority;
            const std::vector< IniFile::Entry >& entries = ini.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string section = PathUtils::ToLowerAscii( entries[ i ].section );
                if( section == "pathredirections" )
                {
                    config.redirects.push_back(
                        std::make_pair( entries[ i ].key, entries[ i ].value ) );
                }
                else if( section == "pathhandlers" )
                {
                    config.handlers.push_back(
                        std::make_pair( entries[ i ].key, entries[ i ].value ) );
                }
            }
            return !config.redirects.empty() || !config.handlers.empty();
        }

        void ModRedirectMap::Clear()
        {
            m_Configs.clear();
        }

        void ModRedirectMap::Add( const ModRedirectConfig& config )
        {
            for( std::size_t i = 0; i < m_Configs.size(); ++i )
            {
                if( PathUtils::ToLowerAscii( m_Configs[ i ].modFileName ) ==
                    PathUtils::ToLowerAscii( config.modFileName ) )
                {
                    m_Configs[ i ] = config; // idempotent registration
                    return;
                }
            }
            m_Configs.push_back( config );
        }

        std::string ModRedirectMap::NormalizePath( const std::string& path )
        {
            std::string out;
            out.reserve( path.size() );
            for( std::size_t i = 0; i < path.size(); ++i )
            {
                const char c = path[ i ] == '\\' ? '/' : path[ i ];
                // Collapse repeated separators: the original launcher's INI
                // files use escaped backslashes ("art\\cars\\x.p3d").
                if( c == '/' && !out.empty() && out[ out.size() - 1 ] == '/' )
                {
                    continue;
                }
                out += c;
            }
            while( !out.empty() && out[ out.size() - 1 ] == '/' )
            {
                out.erase( out.size() - 1 );
            }
            return PathUtils::ToLowerAscii( out );
        }

        bool ModRedirectMap::Matches( const std::string& pattern,
                                      const std::string& path )
        {
            const std::string normalizedPattern = NormalizePath( pattern );
            const std::string normalizedPath = NormalizePath( path );
            return WildcardMatch( normalizedPattern.c_str(),
                                  normalizedPath.c_str() );
        }

        bool ModRedirectMap::IsAllowedTarget( const std::string& path )
        {
            if( path.empty() || HasControlOrScheme( path ) )
            {
                return false;
            }

            std::string value;
            value.reserve( path.size() );
            for( std::size_t i = 0; i < path.size(); ++i )
            {
                const char c = path[ i ] == '\\' ? '/' : path[ i ];
                if( c == '/' && !value.empty() && value[ value.size() - 1 ] == '/' )
                {
                    continue; // collapsed escaped separators
                }
                value += c;
            }

            const std::string lowered = PathUtils::ToLowerAscii( value );
            if( !lowered.empty() && lowered[ 0 ] == '/' )
            {
                // Only the virtual roots are valid absolute destinations.
                if( lowered.compare( 0, 6, "/mods/" ) == 0 )
                {
                    value = value.substr( 6 );
                }
                else if( lowered.compare( 0, 10, "/gamedata/" ) == 0 )
                {
                    value = value.substr( 10 );
                }
                else
                {
                    return false;
                }
            }

            std::string normalized;
            if( !PathUtils::NormalizeVirtualPath( value, normalized ) )
            {
                return false; // empty or contains '..'
            }
            return !IsUserDataPath( normalized );
        }

        bool ModRedirectMap::IsAllowedHandlerScript( const std::string& script )
        {
            if( script.empty() || script[ 0 ] == '/' || script[ 0 ] == '\\' ||
                HasControlOrScheme( script ) )
            {
                return false;
            }

            std::string normalized;
            if( !PathUtils::NormalizeVirtualPath( script, normalized ) )
            {
                return false;
            }
            return !IsUserDataPath( normalized );
        }

        RedirectResolution ModRedirectMap::Resolve(
            const std::string& requestedPath ) const
        {
            RedirectResolution result;
            std::string current = NormalizePath( requestedPath );
            if( !current.empty() && current[ 0 ] == '/' )
            {
                current.erase( 0, 1 ); // engine paths are relative
            }
            if( !IsAllowedTarget( current ) )
            {
                return result;
            }

            std::vector< OrderedConfig > ordered;
            ordered.reserve( m_Configs.size() );
            for( std::size_t i = 0; i < m_Configs.size(); ++i )
            {
                OrderedConfig entry;
                entry.config = &m_Configs[ i ];
                entry.index = i;
                ordered.push_back( entry );
            }
            std::sort( ordered.begin(), ordered.end(), &PriorityFirst );

            std::set< std::string > visited;

            for( int depth = 0; depth < 8; ++depth )
            {
                if( !visited.insert( current ).second )
                {
                    result.cyclic = true;
                    return result;
                }

                // 1. Exact [PathRedirections], highest priority first.
                bool redirected = false;
                for( std::size_t i = 0; i < ordered.size() && !redirected; ++i )
                {
                    const ModRedirectConfig& config = *ordered[ i ].config;
                    for( std::size_t j = 0; j < config.redirects.size(); ++j )
                    {
                        if( NormalizePath( config.redirects[ j ].first ) != current )
                        {
                            continue;
                        }
                        if( !IsAllowedTarget( config.redirects[ j ].second ) )
                        {
                            continue; // broken entry: let a valid one win
                        }
                        current = NormalizePath( config.redirects[ j ].second );
                        if( current.compare( 0, 10, "/gamedata/" ) == 0 )
                        {
                            // Match the engine's relative view on the next step.
                            current.erase( 0, 10 );
                        }
                        result.type = RedirectResolution::Redirect;
                        result.target = config.redirects[ j ].second;
                        result.modFileName = config.modFileName;
                        result.priority = config.priority;
                        redirected = true;
                        break;
                    }
                }
                if( redirected )
                {
                    continue;
                }

                // 2. Wildcard [PathHandlers], highest priority first.
                for( std::size_t i = 0; i < ordered.size(); ++i )
                {
                    const ModRedirectConfig& config = *ordered[ i ].config;
                    for( std::size_t j = 0; j < config.handlers.size(); ++j )
                    {
                        if( !IsAllowedHandlerScript( config.handlers[ j ].second ) )
                        {
                            continue;
                        }
                        if( !Matches( config.handlers[ j ].first, current ) )
                        {
                            continue;
                        }
                        result.type = RedirectResolution::Handler;
                        result.target = config.handlers[ j ].second;
                        result.modFileName = config.modFileName;
                        result.priority = config.priority;
                        return result;
                    }
                }
                return result;
            }

            result.cyclic = true;
            return result;
        }

        // Captures Output() into the handler's generated file contents. The
        // same callback logs to the diagnostics sink once per execution when
        // not capturing (init script) or when the host flushes the result.
        struct CaptureDiagnostics : public LuaDiagnostics
        {
            CaptureDiagnostics()
                : fallback( NULL ), target( NULL ), capturing( false ),
                  wroteOutput( false )
            {
            }

            void Output( const std::string& message )
            {
                if( capturing && target != NULL )
                {
                    *target += message;
                    wroteOutput = true;
                }
                else if( fallback != NULL )
                {
                    fallback->Output( message );
                }
            }
            void Alert( const std::string& message )
            {
                if( fallback != NULL )
                {
                    fallback->Alert( message );
                }
            }
            void Pause()
            {
                if( fallback != NULL )
                {
                    fallback->Pause();
                }
            }

            LuaDiagnostics* fallback;
            std::string* target;
            bool capturing;
            bool wroteOutput;
        };

        struct PathHandlerHost::State
        {
            State( const std::shared_ptr< const VfsSnapshot >& currentSnapshot,
                   const std::string& modFileName,
                   LuaDiagnostics* diagnostics,
                   unsigned long long instructionLimit,
                   const std::shared_ptr< BaseGameFileSystem >& baseFiles )
                : capture(),
                  state(),
                  files( currentSnapshot, baseFiles ),
                  context( modFileName ),
                  snapshot( currentSnapshot ),
                  configurationRevision( 0 )
            {
                capture.fallback = diagnostics;
                capture.target = &captured;
                state.SetInstructionLimit( instructionLimit );
                RegisterLauncherAPI( state, files, context, capture );
            }

            CaptureDiagnostics capture;
            std::string captured;
            LuaState state;
            VfsLuaFileSystem files;
            MmlLuaModContext context;
            std::shared_ptr< const VfsSnapshot > snapshot;
            unsigned long long configurationRevision;
        };

        bool RegisterRedirect( LuaState& state, std::string& target )
        {
            lua_State* lua = state.GetInternalState();
            if( lua == NULL )
            {
                return false;
            }
            lua_pushlightuserdata( lua, &target );
            lua_setfield( lua, LUA_REGISTRYINDEX, kRedirectRegistryKey );
            lua_pushcfunction( lua, &ApiRedirect );
            lua_setglobal( lua, "Redirect" );
            return true;
        }

        bool RunPathHandler( LuaState& state, const LuaFileSystem& files,
                             const std::string& modFileName,
                             const std::string& script,
                             std::string& redirectedPath,
                             std::string& error )
        {
            redirectedPath.clear();
            error.clear();

            if( !ModRedirectMap::IsAllowedHandlerScript( script ) )
            {
                error = "invalid path handler script: " + script;
                return false;
            }

            const std::string path = "/Mods/" + modFileName + "/" + script;
            std::string code;
            if( !files.ReadFile( path, code ) )
            {
                error = "path handler not found: " + path;
                return false;
            }

            std::string target;
            if( !RegisterRedirect( state, target ) )
            {
                error = "cannot register Redirect";
                return false;
            }
            if( !state.Execute( code, error ) )
            {
                return false;
            }
            if( !target.empty() && !ModRedirectMap::IsAllowedTarget( target ) )
            {
                error = "invalid redirect destination: " + target;
                return false;
            }
            redirectedPath = target;
            return true;
        }

        PathHandlerHost::PathHandlerHost( LuaDiagnostics* diagnostics,
                                          unsigned long long instructionLimit,
                                          const std::shared_ptr< BaseGameFileSystem >& baseFiles )
            : m_Diagnostics( diagnostics ),
              m_InstructionLimit( instructionLimit ),
              m_BaseFiles( baseFiles )
        {
        }

        PathHandlerHost::~PathHandlerHost()
        {
            Reset();
        }

        void PathHandlerHost::SetInstructionLimit( unsigned long long limit )
        {
            std::lock_guard< std::mutex > lock( m_Mutex );
            m_InstructionLimit = limit;
            for( std::map< std::string, std::shared_ptr< State > >::iterator it =
                     m_States.begin(); it != m_States.end(); ++it )
            {
                if( it->second )
                {
                    it->second->state.SetInstructionLimit( limit );
                }
            }
        }

        void PathHandlerHost::Reset()
        {
            std::lock_guard< std::mutex > lock( m_Mutex );
            m_States.clear();
        }

        bool PathHandlerHost::Run( const std::shared_ptr< const VfsSnapshot >& snapshot,
                                   const std::string& modFileName,
                                   const std::string& script,
                                   const std::string& requestedPath,
                                   std::string& redirectedPath,
                                   std::string& error,
                                   std::string* output,
                                   bool* hasOutput )
        {
            redirectedPath.clear();
            error.clear();
            if( output != NULL )
            {
                output->clear();
            }
            if( hasOutput != NULL )
            {
                *hasOutput = false;
            }
            if( !snapshot || modFileName.empty() )
            {
                error = "no VFS snapshot or mod for path handler";
                return false;
            }
            if( m_Diagnostics == NULL )
            {
                error = "no diagnostics sink for path handler";
                return false;
            }

            std::lock_guard< std::mutex > lock( m_Mutex );
            const std::string key = PathUtils::ToLowerAscii( modFileName );
            std::shared_ptr< State >& slot = m_States[ key ];
            const unsigned long long configurationRevision =
                ModConfiguration::GetInstance().GetRevision();
            if( !slot || slot->snapshot.get() != snapshot.get() ||
                slot->configurationRevision != configurationRevision )
            {
                slot = std::shared_ptr< State >(
                    new State( snapshot, modFileName, m_Diagnostics,
                               m_InstructionLimit, m_BaseFiles ) );
                if( !slot->state.IsValid() )
                {
                    m_States.erase( key );
                    error = "cannot create Lua state for path handlers";
                    return false;
                }
                slot->configurationRevision = configurationRevision;
                RunInitScript( *slot, modFileName );
            }

            slot->context.SetCurrentPath( requestedPath );
            slot->captured.clear();
            slot->capture.wroteOutput = false;
            slot->capture.capturing = true;
            const bool ok = RunPathHandler( slot->state, slot->files,
                                            modFileName, script,
                                            redirectedPath, error );
            slot->capture.capturing = false;
            if( ok && slot->capture.wroteOutput && m_Diagnostics != NULL )
            {
                // Keep a diagnostic trace; the actual content is returned to
                // the caller (RadSource) so Output() semantics match the
                // launcher's path handlers.
                m_Diagnostics->Output( slot->captured );
            }
            if( output != NULL )
            {
                *output = slot->captured;
            }
            if( hasOutput != NULL )
            {
                *hasOutput = ok && slot->capture.wroteOutput;
            }
            if( !ok )
            {
                // A failed handler may have left launcher-script globals (for
                // example Game.lua's LastPath/OpenScopes) half-open. Reusing
                // that state poisons every later handler of the mod and turns
                // generated mission/vehicle files into FileNotFound. Drop the
                // state so the next request starts cleanly.
                m_States.erase( key );
            }
            return ok;
        }

        void PathHandlerHost::RunInitScript( State& entry,
                                             const std::string& modFileName )
        {
            // The launcher's LuaSupport runs the mod's CustomFiles.lua once at
            // startup and later scripts reuse its globals (Paths, P3D, ...).
            // Reproduce that: execute it in the mod's persistent state, keep
            // every global it managed to define and log where it stopped.
            std::string code;
            if( !entry.files.ReadFile(
                    "/Mods/" + modFileName + "/CustomFiles.lua", code ) )
            {
                return; // the mod has no init script
            }

            entry.context.SetCurrentPath( std::string() );
            std::string error;
            if( !entry.state.Execute( code, error ) )
            {
                Log::Info( "[MobileModLoader] %s: CustomFiles.lua stopped: %s",
                           modFileName.c_str(), error.c_str() );
            }
            else
            {
                Log::Info( "[MobileModLoader] %s: CustomFiles.lua finished",
                           modFileName.c_str() );
            }
        }
    }
}
