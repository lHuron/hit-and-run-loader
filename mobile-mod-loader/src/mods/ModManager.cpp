#include "MobileModLoader.h"

#include "Localization.h"
#include "Log.h"
#include "archive/LspaArchive.h"
#include "compat/CapabilityRegistry.h"
#include "compat/HackRegistry.h"
#include "metadata/IniFile.h"
#include "metadata/MetaIni.h"
#include "mods/ModContent.h"
#include "mods/ModScanner.h"
#include "settings/ModSettings.h"
#include "util/PathUtils.h"

namespace MobileModLoader
{
    namespace
    {
        const std::size_t kMaxMetaIniSize = 1024 * 1024; // 1 MiB

        const LspaArchive::Entry* FindMetaIni( const LspaArchive& archive )
        {
            const LspaArchive::Entry* best = NULL;
            const std::vector< LspaArchive::Entry >& entries = archive.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string name = PathUtils::ToLowerAscii(
                    PathUtils::FileName( entries[ i ].path ) );
                if( name != "meta.ini" )
                {
                    continue;
                }
                if( entries[ i ].path == "Meta.ini" )
                {
                    return &entries[ i ];
                }
                if( best == NULL || entries[ i ].path.size() < best->path.size() )
                {
                    best = &entries[ i ];
                }
            }
            return best;
        }

        // The launcher's protection rewrites a mod as Meta.ini + Data1 +
        // Data2, so the real tree is no longer visible at the top level.
        bool HasProtectedEntries( const LspaArchive& archive )
        {
            bool hasData = false;
            bool hasCustomFiles = false;
            const std::vector< LspaArchive::Entry >& entries = archive.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string path = PathUtils::ToLowerAscii(
                    PathUtils::NormalizeSeparators( entries[ i ].path ) );
                if( path == "data1" || path == "data2" )
                {
                    hasData = true;
                }
                else if( PathUtils::StartsWithCaseInsensitive( path, "customfiles/" ) )
                {
                    hasCustomFiles = true;
                }
            }
            return hasData && !hasCustomFiles;
        }

        bool HasEncryptionSupportHack( const IniFile& ini )
        {
            const std::vector< std::string > hacks =
                ini.GetValues( "Miscellaneous", "RequiredHack" );
            for( std::size_t i = 0; i < hacks.size(); ++i )
            {
                if( PathUtils::ToLowerAscii( hacks[ i ] ) == "encryptionsupport" )
                {
                    return true;
                }
            }
            return false;
        }

        // Projects the typed declarations onto the four legacy capability
        // vectors. This preserves CollectValues() exactly: known keys only,
        // empty values skipped, per-key file order, duplicates kept and no
        // section filtering. Other declaration kinds remain typed-only.
        void CollectLegacyCapabilities(
            const std::vector< ModDeclaration >& declarations,
            ModCapabilities& capabilities )
        {
            for( std::size_t i = 0; i < declarations.size(); ++i )
            {
                const ModDeclaration& declaration = declarations[ i ];
                if( declaration.value.empty() )
                {
                    continue;
                }
                if( declaration.kind == ModDeclarationKind::RequiredHack )
                {
                    capabilities.requiredHacks.push_back( declaration.value );
                }
                else if( declaration.kind == ModDeclarationKind::OptionalHack )
                {
                    capabilities.optionalHacks.push_back( declaration.value );
                }
                else if( declaration.kind == ModDeclarationKind::RequiredMod )
                {
                    capabilities.requiredMods.push_back( declaration.value );
                }
                else if( declaration.kind == ModDeclarationKind::ConflictingMod )
                {
                    capabilities.conflictingMods.push_back( declaration.value );
                }
            }
        }

        // The reward script is the one content gate that already exists.
        // `largestSize` reports the biggest reward script found, so the scan
        // can flag scripts that the catalog will not be able to read.
        bool ProvidesRewardScript( const LspaArchive& archive,
                                   unsigned long long* largestSize = NULL )
        {
            if( largestSize != NULL )
            {
                *largestSize = 0;
            }
            const std::string reward = "scripts/missions/rewards.mfk";
            const std::string e3 = "scripts/missions/e3rwrds.mfk";
            bool found = false;
            const std::vector< LspaArchive::Entry >& entries = archive.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string path = PathUtils::ToLowerAscii(
                    PathUtils::NormalizeSeparators( entries[ i ].path ) );
                const auto matches = [ &path ]( const std::string& suffix ) -> bool {
                    return path.size() >= suffix.size() &&
                           path.compare( path.size() - suffix.size(), suffix.size(),
                                         suffix ) == 0;
                };
                if( matches( reward ) || matches( e3 ) )
                {
                    found = true;
                    if( largestSize != NULL && entries[ i ].size > *largestSize )
                    {
                        *largestSize = entries[ i ].size;
                    }
                }
            }
            return found;
        }

        // True when the mod ships Lua code that the launcher would run
        // through LuaSupport: a CustomFiles.lua init script or Lua path
        // handlers in CustomFiles.ini. This port has no Lua runtime, so the
        // mod is reported as requiring LuaSupport.
        bool UsesLua( LspaArchive& archive )
        {
            if( archive.FindFile( "CustomFiles.lua" ) != NULL )
            {
                return true;
            }

            const LspaArchive::Entry* entry = archive.FindFile( "CustomFiles.ini" );
            if( entry == NULL )
            {
                return false;
            }
            std::vector< unsigned char > raw;
            std::string error;
            if( !archive.ReadFile( entry->path, raw, 1024 * 1024, error ) )
            {
                return false;
            }
            IniFile ini;
            ini.Parse( std::string( raw.begin(), raw.end() ) );
            return ini.HasSection( "PathHandlers" );
        }
    }

    ModManager& ModManager::GetInstance()
    {
        static ModManager instance;
        return instance;
    }

    ModManager::ModManager()
        : m_Settings( new ModSettings() ),
          m_ScanGeneration( 0 ),
          m_ScanForcesRehash( false )
    {
    }

    ModManager::~ModManager()
    {
        delete m_Settings;
    }

    void ModManager::SetModsDirectory( const std::string& directory )
    {
        m_ModsDirectory = directory;
    }

    const std::string& ModManager::GetModsDirectory() const
    {
        return m_ModsDirectory;
    }

    bool ModManager::Refresh()
    {
        return Scan( true );
    }

    bool ModManager::RefreshAutomatic()
    {
        return Scan( false );
    }

    bool ModManager::Scan( bool forceRehash )
    {
        ++m_ScanGeneration;
        m_ScanForcesRehash = forceRehash;
        m_Mods.clear();
        m_InvalidMods.clear();
        m_LastError.clear();

        if( m_ModsDirectory.empty() )
        {
            m_LastError = "mods directory not configured";
            Log::Error( "[MobileModLoader] %s", m_LastError.c_str() );
            return false;
        }

        std::vector< std::string > archives;
        std::string error;
        if( !ModScanner::FindLmlmFiles( m_ModsDirectory, archives, error ) )
        {
            m_LastError = error;
            Log::Error( "[MobileModLoader] %s", error.c_str() );
            return false;
        }

        for( std::size_t i = 0; i < archives.size(); ++i )
        {
            ModInfo info;
            info.archivePath = archives[ i ];
            info.fileName = PathUtils::FileName( archives[ i ] );
            info.valid = false;
            info.enabled = false;
            info.hasRewardScript = false;
            info.rewardScripts = RewardScriptInfo();

            LspaArchive archive;
            std::string archiveError;
            if( !archive.Open( archives[ i ], archiveError ) )
            {
                info.error = archiveError;
                m_InvalidMods.push_back( info );
                continue;
            }

            const LspaArchive::Entry* meta = FindMetaIni( archive );
            if( meta == NULL )
            {
                info.error = "Meta.ini not found";
                m_InvalidMods.push_back( info );
                continue;
            }
            if( meta->size > kMaxMetaIniSize )
            {
                info.error = "Meta.ini is too large";
                m_InvalidMods.push_back( info );
                continue;
            }

            std::vector< unsigned char > raw;
            if( !archive.ReadFile( meta->path, raw, kMaxMetaIniSize, archiveError ) )
            {
                info.error = archiveError;
                m_InvalidMods.push_back( info );
                continue;
            }

            IniFile ini;
            ini.Parse( std::string( raw.begin(), raw.end() ) );
            ExtractMetadata( ini, PathUtils::Stem( archives[ i ] ), info.metadata );

            // Protected mods are listed so the UI can explain why they are
            // not usable, but they are never valid, enabled or mounted.
            if( HasEncryptionSupportHack( ini ) || HasProtectedEntries( archive ) )
            {
                info.error =
                    "Mod protegido contra decompilacion (EncryptionSupport/Data1/Data2): "
                    "no compatible con v0.7.0";
                m_InvalidMods.push_back( info );
                continue;
            }

            info.valid = true;
            info.enabled = m_Settings->IsEnabled( info.fileName );
            unsigned long long rewardScriptSize = 0;
            info.hasRewardScript = ProvidesRewardScript( archive, &rewardScriptSize );
            if( info.hasRewardScript )
            {
                if( rewardScriptSize > kMaxRewardScriptSize )
                {
                    info.rewardScripts.status = RewardScriptStatus::TooLarge;
                    info.rewardScripts.error =
                        "reward script is too large (limit 1 MiB)";
                }
                else
                {
                    // Readability is known after the VFS build reads it.
                    info.rewardScripts.status = RewardScriptStatus::Unchecked;
                }
            }
            CollectLegacyCapabilities( info.metadata.declarations,
                                       info.capabilities );
            if( UsesLua( archive ) )
            {
                info.capabilities.requiredHacks.push_back( "LuaSupport" );
            }

            m_Mods.push_back( info );
        }

        RecomputeCapabilities();

        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            if( m_Mods[ i ].capabilities.compatibility != ModCompatibility::Compatible )
            {
                Log::Info( "[MobileModLoader] %s: %s", m_Mods[ i ].fileName.c_str(),
                           m_Mods[ i ].capabilities.compatibilityReason.c_str() );
            }
        }

        Log::Info( "[MobileModLoader] Mod scan: %u valid, %u invalid in '%s'",
                   static_cast< unsigned int >( m_Mods.size() ),
                   static_cast< unsigned int >( m_InvalidMods.size() ),
                   m_ModsDirectory.c_str() );
        return true;
    }

    const std::vector< ModInfo >& ModManager::GetMods() const
    {
        return m_Mods;
    }

    const std::vector< ModInfo >& ModManager::GetInvalidMods() const
    {
        return m_InvalidMods;
    }

    std::size_t ModManager::GetModCount() const
    {
        return m_Mods.size();
    }

    std::size_t ModManager::GetInvalidModCount() const
    {
        return m_InvalidMods.size();
    }

    const std::string& ModManager::GetLastError() const
    {
        return m_LastError;
    }

    bool ModManager::LoadModSettings( const std::string& path )
    {
        if( !m_Settings->Load( path, CanonicalHackId ) )
        {
            return false;
        }
        Localization::Language language = Localization::Language::Spanish;
        if( Localization::ParseLanguage( m_Settings->GetUiLanguage(),
                                         language ) )
        {
            Localization::SetLanguage( language );
        }
        else
        {
            Localization::SetLanguage( Localization::Language::Spanish );
        }
        return true;
    }

    bool ModManager::SaveModSettings()
    {
        return m_Settings->Save();
    }

    bool ModManager::HasModSettingsStorage() const
    {
        return m_Settings->HasStorage();
    }

    const std::string& ModManager::GetModSettingsPath() const
    {
        return m_Settings->GetPath();
    }

    void ModManager::RecomputeCapabilities()
    {
        const CapabilityRegistry& capabilities = CapabilityRegistry::GetInstance();

        // Dependencies are matched by file name, stem or InternalName. Valid
        // mods expose their enabled state; invalid ones are installed but
        // cannot be enabled.
        std::vector< ModDependency > installed;
        installed.reserve( m_Mods.size() + m_InvalidMods.size() );
        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            const ModInfo& info = m_Mods[ i ];
            ModDependency dependency;
            dependency.fileName = info.fileName;
            dependency.internalName = info.metadata.internalName;
            dependency.enabled = info.enabled;
            dependency.usable = true;
            dependency.compatible =
                !capabilities.HasUnsupportedHacks( info.capabilities );
            dependency.declaredConflicts = info.capabilities.conflictingMods;
            installed.push_back( dependency );
        }
        for( std::size_t i = 0; i < m_InvalidMods.size(); ++i )
        {
            const ModInfo& info = m_InvalidMods[ i ];
            ModDependency dependency;
            dependency.fileName = info.fileName;
            dependency.internalName = info.metadata.internalName;
            dependency.enabled = false;
            dependency.usable = false;
            dependency.compatible = false;
            installed.push_back( dependency );
        }

        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            ModInfo& info = m_Mods[ i ];
            ModDependency self;
            self.fileName = info.fileName;
            self.internalName = info.metadata.internalName;
            self.enabled = info.enabled;
            self.usable = true;

            std::string reason;
            ModCompatibility compatibility =
                capabilities.Evaluate( info.capabilities, self, installed, reason );

            if( !capabilities.IsRewardContentAvailable() && info.hasRewardScript )
            {
                if( !reason.empty() )
                {
                    reason += "; ";
                }
                reason += "recompensas bloqueadas hasta ampliar los limites";
                compatibility = ModCompatibility::Partial;
            }

            if( info.rewardScripts.status == RewardScriptStatus::TooLarge ||
                info.rewardScripts.status == RewardScriptStatus::ReadError )
            {
                if( !reason.empty() )
                {
                    reason += "; ";
                }
                reason += "recompensas no legibles";
                if( !info.rewardScripts.error.empty() )
                {
                    reason += ": " + info.rewardScripts.error;
                }
                compatibility = ModCompatibility::Partial;
            }

            info.capabilities.compatibility = compatibility;
            info.capabilities.compatibilityReason = reason;
        }
    }

    void ModManager::ApplyRewardScriptStatuses(
        const std::map< std::string, RewardScriptInfo >& statuses )
    {
        if( statuses.empty() )
        {
            return;
        }

        bool changed = false;
        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            ModInfo& info = m_Mods[ i ];
            const std::string key = PathUtils::ToLowerAscii( info.fileName );
            const std::map< std::string, RewardScriptInfo >::const_iterator it =
                statuses.find( key );
            if( it == statuses.end() )
            {
                continue;
            }
            if( info.rewardScripts.status != it->second.status ||
                info.rewardScripts.error != it->second.error )
            {
                info.rewardScripts = it->second;
                changed = true;
            }
        }
        if( changed )
        {
            RecomputeCapabilities();
        }
    }

    bool ModManager::SetModEnabled( const std::string& fileName, bool enabled )
    {
        // Invalid mods are never in m_Mods, so they can never be enabled.
        if( !m_Settings->HasStorage() )
        {
            return false;
        }

        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            if( PathUtils::ToLowerAscii( m_Mods[ i ].fileName ) !=
                PathUtils::ToLowerAscii( fileName ) )
            {
                continue;
            }

            const bool previous = m_Mods[ i ].enabled;
            m_Mods[ i ].enabled = enabled;
            m_Settings->SetEnabled( m_Mods[ i ].fileName, enabled );
            if( !m_Settings->Save() )
            {
                m_Mods[ i ].enabled = previous;
                m_Settings->SetEnabled( m_Mods[ i ].fileName, previous );
                return false;
            }
            // Conflicts and dependencies depend on who is enabled.
            RecomputeCapabilities();
            return true;
        }
        return false;
    }

    bool ModManager::IsModEnabled( const std::string& fileName ) const
    {
        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            if( PathUtils::ToLowerAscii( m_Mods[ i ].fileName ) ==
                PathUtils::ToLowerAscii( fileName ) )
            {
                return m_Mods[ i ].enabled;
            }
        }
        return false;
    }

    bool ModManager::IsSidebarCompact() const
    {
        return m_Settings->IsCompactSidebar();
    }

    bool ModManager::SetSidebarCompact( bool compact )
    {
        if( !m_Settings->HasStorage() )
        {
            return false;
        }
        const bool previous = m_Settings->IsCompactSidebar();
        m_Settings->SetCompactSidebar( compact );
        if( !m_Settings->Save() )
        {
            m_Settings->SetCompactSidebar( previous );
            return false;
        }
        return true;
    }

    bool ModManager::IsModDependencyButtonVisible() const
    {
        return m_Settings->IsModDependencyButtonVisible();
    }

    const std::string& ModManager::GetUiLanguage() const
    {
        return m_Settings->GetUiLanguage();
    }

    bool ModManager::SetUiLanguage( const std::string& code )
    {
        if( !m_Settings->HasStorage() )
        {
            return false;
        }
        Localization::Language language = Localization::Language::Spanish;
        if( !Localization::ParseLanguage( code, language ) )
        {
            return false;
        }
        const std::string previous = m_Settings->GetUiLanguage();
        const std::string canonical = Localization::LanguageCode( language );
        if( previous == canonical )
        {
            Localization::SetLanguage( language );
            return true;
        }
        if( !m_Settings->SetUiLanguage( canonical ) )
        {
            return false;
        }
        if( !m_Settings->Save() )
        {
            m_Settings->SetUiLanguage( previous );
            return false;
        }
        Localization::SetLanguage( language );
        return true;
    }

    bool ModManager::SetModDependencyButtonVisible( bool visible )
    {
        if( !m_Settings->HasStorage() )
        {
            return false;
        }
        const bool previous = m_Settings->IsModDependencyButtonVisible();
        m_Settings->SetModDependencyButtonVisible( visible );
        if( !m_Settings->Save() )
        {
            m_Settings->SetModDependencyButtonVisible( previous );
            return false;
        }
        return true;
    }

    bool ModManager::IsBuiltinHackEnabled( const std::string& id,
                                           bool defaultValue ) const
    {
        return m_Settings->IsHackEnabled( CanonicalHackId( id ), defaultValue );
    }

    bool ModManager::SetBuiltinHackEnabled( const std::string& id, bool enabled )
    {
        if( !m_Settings->HasStorage() )
        {
            return false;
        }
        const std::string canonicalId = CanonicalHackId( id );
        const bool hadPrevious = m_Settings->HasHackEnabled( canonicalId );
        const bool previous = m_Settings->IsHackEnabled( canonicalId, false );
        m_Settings->SetHackEnabled( canonicalId, enabled );
        if( !m_Settings->Save() )
        {
            if( hadPrevious )
            {
                m_Settings->SetHackEnabled( canonicalId, previous );
            }
            return false;
        }
        return true;
    }

    bool ModManager::GetBuiltinHackOption( const std::string& id,
                                           const std::string& key,
                                           std::string& value ) const
    {
        return m_Settings->GetHackOption( CanonicalHackId( id ), key, value );
    }

    bool ModManager::SetBuiltinHackOption( const std::string& id,
                                           const std::string& key,
                                           const std::string& value )
    {
        if( !m_Settings->HasStorage() )
        {
            return false;
        }
        const std::string canonicalId = CanonicalHackId( id );
        std::string previous;
        const bool hadPrevious =
            m_Settings->GetHackOption( canonicalId, key, previous );
        if( !m_Settings->SetHackOption( canonicalId, key, value ) )
        {
            return true;
        }
        if( !m_Settings->Save() )
        {
            if( hadPrevious )
            {
                m_Settings->SetHackOption( canonicalId, key, previous );
            }
            return false;
        }
        return true;
    }

    const std::vector< std::string >& ModManager::GetLoadOrder() const
    {
        return m_Settings->GetLoadOrder();
    }

    bool ModManager::SetLoadOrder( const std::vector< std::string >& order )
    {
        const std::vector< std::string > previous = m_Settings->GetLoadOrder();
        if( !m_Settings->SetLoadOrder( order ) )
        {
            return true; // no effective change
        }
        if( !m_Settings->Save() )
        {
            m_Settings->SetLoadOrder( previous ); // in-memory revert
            return false;
        }
        return true;
    }

    std::vector< std::string > ModManager::GetEffectiveLoadOrder() const
    {
        std::vector< std::string > known;
        for( std::size_t i = 0; i < m_Mods.size(); ++i )
        {
            known.push_back( m_Mods[ i ].fileName );
        }
        for( std::size_t i = 0; i < m_InvalidMods.size(); ++i )
        {
            known.push_back( m_InvalidMods[ i ].fileName );
        }
        const std::vector< std::string > effective =
            m_Settings->GetEffectiveLoadOrder( known );

        // The PC launcher moves every ForceOverride mod after the other
        // required mods (GetRequiredModsAndHacks), so it wins file and path
        // handler conflicts even when its file name or the configured load
        // order would put it earlier. Mods such as HUD Tweaks rely on that.
        const auto hasForceOverride = []( const ModInfo& info ) -> bool
        {
            for( std::size_t i = 0;
                 i < info.metadata.declarations.size(); ++i )
            {
                const ModDeclaration& declaration =
                    info.metadata.declarations[ i ];
                if( declaration.kind != ModDeclarationKind::ForceOverride )
                {
                    continue;
                }
                const std::string value =
                    PathUtils::ToLowerAscii( declaration.value );
                return !value.empty() && value != "0" &&
                       value != "false" && value != "no";
            }
            return false;
        };

        std::vector< std::string > ordered;
        std::vector< std::string > forced;
        ordered.reserve( effective.size() );
        for( std::size_t i = 0; i < effective.size(); ++i )
        {
            bool isForced = false;
            for( std::size_t m = 0; m < m_Mods.size(); ++m )
            {
                if( PathUtils::ToLowerAscii( m_Mods[ m ].fileName ) ==
                    PathUtils::ToLowerAscii( effective[ i ] ) )
                {
                    isForced = hasForceOverride( m_Mods[ m ] );
                    break;
                }
            }
            if( isForced )
            {
                forced.push_back( effective[ i ] );
            }
            else
            {
                ordered.push_back( effective[ i ] );
            }
        }
        ordered.insert( ordered.end(), forced.begin(), forced.end() );
        return ordered;
    }

    unsigned long long ModManager::GetSettingsRevision() const
    {
        return m_Settings->GetRevision();
    }

    unsigned long long ModManager::GetScanGeneration() const
    {
        return m_ScanGeneration;
    }

    bool ModManager::GetScanForcesRehash() const
    {
        return m_ScanForcesRehash;
    }
}
