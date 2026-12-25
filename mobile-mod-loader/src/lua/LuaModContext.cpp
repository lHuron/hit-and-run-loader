#include "LuaModContext.h"

#include "MobileModLoader.h"
#include "Log.h"
#include "compat/HackRegistry.h"
#include "settings/ModConfiguration.h"
#include "settings/ModSettings.h"
#include "util/PathUtils.h"

namespace MobileModLoader
{
    namespace Lua
    {
        namespace
        {
            void CollectModSettings(
                const ModConfiguration* configuration,
                const ModInfo& info,
                std::vector< std::pair< std::string, std::string > >& values )
            {
                values.clear();
                const ModConfiguration* store =
                    configuration != NULL ? configuration
                                          : &ModConfiguration::GetInstance();
                store->GetValues( info.fileName, values );

                // Declared settings the user has not stored yet.
                for( std::size_t i = 0; i < info.metadata.settings.size(); ++i )
                {
                    const ModSettingDefinition& definition =
                        info.metadata.settings[ i ];
                    const std::string key =
                        ModConfiguration::NormalizeKey( definition.name );
                    bool stored = false;
                    for( std::size_t j = 0; j < values.size(); ++j )
                    {
                        if( ModConfiguration::NormalizeKey( values[ j ].first ) ==
                            key )
                        {
                            stored = true;
                            break;
                        }
                    }
                    if( stored )
                    {
                        continue;
                    }
                    std::string value;
                    if( definition.ResolveDefault( value ) )
                    {
                        // Keep the Meta.ini spelling: scripts read
                        // Settings.ValidateGameLua with its original case.
                        values.push_back( std::make_pair( definition.name,
                                                          value ) );
                    }
                }
            }

            void AddOptionIfMissing(
                std::vector< std::pair< std::string, std::string > >& values,
                const char* key, const char* value )
            {
                for( std::size_t i = 0; i < values.size(); ++i )
                {
                    if( ModConfiguration::NormalizeKey( values[ i ].first ) ==
                        ModConfiguration::NormalizeKey( key ) )
                    {
                        return;
                    }
                }
                values.push_back( std::make_pair( std::string( key ),
                                                  std::string( value ) ) );
            }

            void CollectBuiltinHackSettings(
                const std::string& name,
                std::vector< std::pair< std::string, std::string > >& values )
            {
                values.clear();
                const std::string canonical =
                    HackRegistry::GetInstance().Canonical( name );
                const HackRegistry::Entry* entry =
                    HackRegistry::GetInstance().Find( canonical );
                if( entry == NULL || !entry->builtin )
                {
                    return;
                }
                const std::string prefix = canonical + ".";
                const ModSettings* settings =
                    ModManager::GetInstance().GetSettings();
                if( settings != NULL )
                {
                    const std::map< std::string, std::string >& options =
                        settings->GetHackOptions();
                    for( std::map< std::string, std::string >::const_iterator it =
                             options.begin();
                         it != options.end(); ++it )
                    {
                        if( it->first.compare( 0, prefix.size(), prefix ) == 0 &&
                            it->first.size() > prefix.size() )
                        {
                            values.push_back( std::make_pair(
                                it->first.substr( prefix.size() ), it->second ) );
                        }
                    }
                }

                // Defaults for built-in hacks whose scripts call
                // GetSettings("HackId"). Only FrameLimiter is known to be
                // queried by mods today; its fallback matches the UI/code.
                if( canonical == PathUtils::ToLowerAscii( "FrameLimiter" ) )
                {
                    AddOptionIfMissing( values, "TargetFrameRate", "60" );
                    AddOptionIfMissing( values, "LimitWhileOnLoadingScreens",
                                        "false" );
                    AddOptionIfMissing( values, "LimitWhileOnMenus", "true" );
                    AddOptionIfMissing( values, "Method", "0" );
                    AddOptionIfMissing( values, "CompensationLimit", "30" );
                    AddOptionIfMissing( values, "HighResolutionTimer", "true" );
                    AddOptionIfMissing( values, "LoadFilesWhileWaiting", "false" );
                }
            }
        }

        namespace
        {
            const ModInfo* FindMod( const std::string& name )
            {
                const std::vector< ModInfo >& mods = ModManager::GetInstance().GetMods();
                const std::string wanted = PathUtils::ToLowerAscii( name );
                for( std::size_t i = 0; i < mods.size(); ++i )
                {
                    if( PathUtils::ToLowerAscii( mods[ i ].fileName ) == wanted ||
                        PathUtils::ToLowerAscii( mods[ i ].metadata.internalName ) == wanted ||
                        PathUtils::ToLowerAscii( PathUtils::Stem( mods[ i ].fileName ) ) == wanted )
                    {
                        return &mods[ i ];
                    }
                }
                return NULL;
            }

        }

        MmlLuaModContext::MmlLuaModContext( const std::string& modFileName,
                                             const std::string& currentPath,
                                             const ModConfiguration* configuration )
            : m_ModFileName( modFileName ),
              m_CurrentPath( currentPath ),
              m_Configuration( configuration )
        {
        }

        std::string MmlLuaModContext::GetModName() const
        {
            const ModInfo* info = FindMod( m_ModFileName );
            if( info == NULL )
            {
                return std::string();
            }
            return !info->metadata.internalName.empty()
                ? info->metadata.internalName
                : PathUtils::Stem( info->fileName );
        }

        std::string MmlLuaModContext::GetMainMod() const
        {
            const std::vector< ModInfo >& mods =
                ModManager::GetInstance().GetMods();
            for( std::size_t i = 0; i < mods.size(); ++i )
            {
                if( !mods[ i ].valid || !mods[ i ].enabled )
                {
                    continue;
                }
                bool isMain = false;
                const ModMetadata& metadata = mods[ i ].metadata;
                for( std::size_t d = 0;
                     d < metadata.declarations.size(); ++d )
                {
                    const ModDeclaration& declaration =
                        metadata.declarations[ d ];
                    if( declaration.kind != ModDeclarationKind::Main )
                    {
                        continue;
                    }
                    const std::string value =
                        PathUtils::ToLowerAscii( declaration.value );
                    if( !value.empty() && value != "0" &&
                        value != "false" && value != "no" )
                    {
                        isMain = true;
                    }
                    break;
                }
                if( !isMain )
                {
                    continue;
                }
                if( !metadata.internalName.empty() )
                {
                    return metadata.internalName;
                }
                return PathUtils::Stem( mods[ i ].fileName );
            }
            return std::string();
        }

        std::string MmlLuaModContext::GetModPath() const
        {
            // Per-mod namespace implemented by VfsLuaFileSystem: entries of
            // the mod's .lmlm (Resources/, Meta.ini, ...) are reachable as
            // /Mods/<file name>/<archive path>.
            const ModInfo* info = FindMod( m_ModFileName );
            if( info == NULL )
            {
                return std::string();
            }
            return "/Mods/" + info->fileName;
        }

        std::string MmlLuaModContext::GetModVersion() const
        {
            const ModInfo* info = FindMod( m_ModFileName );
            return info != NULL ? info->metadata.version : std::string();
        }

        std::string MmlLuaModContext::GetPath() const
        {
            return m_CurrentPath;
        }

        void MmlLuaModContext::SetCurrentPath( const std::string& currentPath )
        {
            m_CurrentPath = currentPath;
        }

        std::string MmlLuaModContext::GetGameLanguage() const
        {
            return MobileModLoader::GetGameLanguage();
        }

        bool MmlLuaModContext::GetSetting( const std::string& name,
                                            std::string& value ) const
        {
            const ModConfiguration* configuration =
                m_Configuration != NULL ? m_Configuration
                                        : &ModConfiguration::GetInstance();
            if( configuration->GetValue( m_ModFileName, name, value ) )
            {
                return true;
            }

            // No stored value: fall back to the Meta.ini default.
            const ModInfo* info = FindMod( m_ModFileName );
            if( info == NULL )
            {
                value.clear();
                return false;
            }
            const std::string wanted = PathUtils::ToLowerAscii( name );
            for( std::size_t i = 0; i < info->metadata.settings.size(); ++i )
            {
                if( PathUtils::ToLowerAscii( info->metadata.settings[ i ].name ) != wanted )
                {
                    continue;
                }
                return info->metadata.settings[ i ].ResolveDefault( value );
            }
            value.clear();
            return false;
        }

        void MmlLuaModContext::GetSettings(
            std::vector< std::pair< std::string, std::string > >& values ) const
        {
            const ModInfo* info = FindMod( m_ModFileName );
            if( info == NULL )
            {
                values.clear();
                return;
            }
            CollectModSettings( m_Configuration, *info, values );
        }

        void MmlLuaModContext::GetSettings(
            const std::string& name,
            std::vector< std::pair< std::string, std::string > >& values ) const
        {
            const std::string wanted = PathUtils::ToLowerAscii( name );
            const std::string currentName =
                PathUtils::ToLowerAscii( GetModName() );
            const std::string currentFile =
                PathUtils::ToLowerAscii( m_ModFileName );
            if( wanted.empty() || wanted == currentName ||
                wanted == currentFile ||
                wanted == PathUtils::ToLowerAscii(
                    PathUtils::Stem( m_ModFileName ) ) )
            {
                GetSettings( values );
                return;
            }

            const ModInfo* info = FindMod( name );
            if( info != NULL )
            {
                CollectModSettings( m_Configuration, *info, values );
                return;
            }

            CollectBuiltinHackSettings( name, values );
        }

        bool MmlLuaModContext::IsModEnabled( const std::string& name ) const
        {
            const ModInfo* info = FindMod( name );
            if( info != NULL )
            {
                return info->enabled;
            }
            // Some launcher built-in features are exposed to Lua as enabled
            // mods (LensFlare has Mod=1, Enabled=1 in its Meta.ini). Treat
            // our Partial/Supported implementation as the built-in mod.
            if( PathUtils::ToLowerAscii( name ) == "lensflare" )
            {
                const CapabilityStatus status =
                    HackRegistry::GetInstance().GetStatus( "LensFlare" );
                return status == CapabilityStatus::Supported ||
                       status == CapabilityStatus::Partial;
            }
            return false;
        }

        bool MmlLuaModContext::IsHackLoaded( const std::string& name ) const
        {
            // A hack is "loaded" when this build has an implementation for it
            // (fully or partially). Unsupported and platform-specific hacks
            // are not.
            const CapabilityStatus status = HackRegistry::GetInstance().GetStatus( name );
            return status == CapabilityStatus::Supported ||
                   status == CapabilityStatus::Partial;
        }

        void MmlLuaModContext::GetEnabledMods(
            std::vector< std::string >& names ) const
        {
            names.clear();
            const std::vector< ModInfo >& mods = ModManager::GetInstance().GetMods();
            for( std::size_t i = 0; i < mods.size(); ++i )
            {
                if( !mods[ i ].enabled )
                {
                    continue;
                }
                names.push_back( !mods[ i ].metadata.internalName.empty()
                    ? mods[ i ].metadata.internalName
                    : PathUtils::Stem( mods[ i ].fileName ) );
            }
            if( IsModEnabled( "LensFlare" ) )
            {
                bool present = false;
                for( std::size_t i = 0; i < names.size(); ++i )
                {
                    if( PathUtils::ToLowerAscii( names[ i ] ) == "lensflare" )
                    {
                        present = true;
                        break;
                    }
                }
                if( !present )
                {
                    names.push_back( "LensFlare" );
                }
            }
        }

        const MobileModLoader::LuaGameHooks*
        MmlLuaModContext::GetGameHooks() const
        {
            return MobileModLoader::GetLuaGameHooks();
        }

        void DefaultLuaDiagnostics::Output( const std::string& message )
        {
            // Path handler Output() carries generated file contents, including
            // binary P3D files. Writing megabytes of binary through Android's
            // %s logger is noisy and truncates at the first NUL; keep textual
            // diagnostics intact but summarize large/binary payloads.
            bool binary = false;
            const std::size_t inspect = message.size() < 256
                ? message.size() : static_cast< std::size_t >( 256 );
            for( std::size_t i = 0; i < inspect; ++i )
            {
                const unsigned char c =
                    static_cast< unsigned char >( message[ i ] );
                if( c == 0 || ( c < 0x20 && c != '\t' && c != '\r' && c != '\n' ) )
                {
                    binary = true;
                    break;
                }
            }
            if( binary || message.size() > 4096 )
            {
                Log::Info( "[Lua] Output (%u bytes)",
                           static_cast< unsigned int >( message.size() ) );
                return;
            }
            Log::Info( "[Lua] %s", message.c_str() );
        }

        void DefaultLuaDiagnostics::Alert( const std::string& message )
        {
            // No blocking message box on the game thread.
            Log::Error( "[Lua] ALERTA: %s", message.c_str() );
        }

        void DefaultLuaDiagnostics::Pause()
        {
            Log::Info( "[Lua] Pause() ignorado (no bloqueante en Android)" );
        }
    }
}
