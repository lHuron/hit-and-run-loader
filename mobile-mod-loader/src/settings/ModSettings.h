#ifndef MOBILE_MOD_LOADER_MOD_SETTINGS_H
#define MOBILE_MOD_LOADER_MOD_SETTINGS_H

#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Optional canonicalizer applied to hack IDs while loading [Hacks] and the
    // ID segment of [HackOptions] keys. NULL keeps the historical behavior.
    typedef std::string (*HackIdNormalizer)( const std::string& id );

    // Persistent per-mod enabled/disabled preferences stored in ModLoader.ini.
    // Keys are normalized file names (lowercase), so they survive a case
    // change in the archive name.
    class ModSettings
    {
    public:
        ModSettings();

        // Loads the INI at `path`. A missing file is not an error (empty
        // settings are returned so Save() can create it). Returns false only
        // when the file exists but cannot be read.
        bool Load( const std::string& path,
                   HackIdNormalizer normalizeHackId = NULL );
        bool Save();

        bool IsEnabled( const std::string& key ) const;
        void SetEnabled( const std::string& key, bool enabled );

        // Ordered list of mod file names (normalized). May contain tombstones
        // for mods that are currently absent.
        const std::vector< std::string >& GetLoadOrder() const;
        bool SetLoadOrder( const std::vector< std::string >& order );

        // Saved entries that still exist, in saved order, followed by known
        // mods not present in the saved list (alphabetical).
        std::vector< std::string > GetEffectiveLoadOrder(
            const std::vector< std::string >& knownMods ) const;

        unsigned long long GetRevision() const;

        // Persisted UI preference ([Interface] CompactSidebar). Defaults to
        // false (expanded sidebar).
        bool IsCompactSidebar() const;
        void SetCompactSidebar( bool compact );

        // Persisted UI preference ([Interface] ShowModDependencyButton).
        // Defaults to false; when enabled, the per-mod dependency/hack/conflict
        // button is shown on mod cards.
        bool IsModDependencyButtonVisible() const;
        void SetModDependencyButtonVisible( bool visible );

        // Persisted Mod Loader UI language ([Interface] Language=es|en|fr|pt|de).
        // Defaults to Spanish to preserve the existing interface.
        const std::string& GetUiLanguage() const;
        bool SetUiLanguage( const std::string& code );

        // Built-in launcher hacks ([Hacks] Enabled=<id>/Disabled=<id> and
        // [HackOptions] Option.<id>.<key>=<value>). Defaults live in the
        // registry entry (enabledByDefault) and in each hack's own fallback.
        bool IsHackEnabled( const std::string& id, bool defaultValue = false ) const;
        void SetHackEnabled( const std::string& id, bool enabled );
        bool HasHackEnabled( const std::string& id ) const;
        bool GetHackOption( const std::string& id, const std::string& key,
                            std::string& value ) const;
        bool SetHackOption( const std::string& id, const std::string& key,
                            const std::string& value );
        const std::map< std::string, std::string >& GetHackOptions() const { return m_HackOptions; }

        const std::string& GetPath() const;
        bool HasStorage() const;
        bool IsDirty() const;

        static std::string NormalizeKey( const std::string& key );
        static bool IsDirectoryWritable( const std::string& directory );
        static bool IsPathWritable( const std::string& path );

        // Returns the first writable candidate, or an empty string.
        static std::string ChoosePath( const std::vector< std::string >& candidates );

    private:
        std::string m_Path;
        std::map< std::string, bool > m_Enabled;
        std::vector< std::string > m_LoadOrder;
        std::map< std::string, bool > m_HackEnabled;
        std::map< std::string, std::string > m_HackOptions;
        bool m_CompactSidebar;
        bool m_ModDependencyButtonVisible;
        std::string m_UiLanguage;
        unsigned long long m_Revision;
        bool m_Dirty;
    };
}

#endif // MOBILE_MOD_LOADER_MOD_SETTINGS_H
