#ifndef MOBILE_MOD_LOADER_MOD_CONFIGURATION_H
#define MOBILE_MOD_LOADER_MOD_CONFIGURATION_H

#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    // Per-mod user settings (the values GetSetting()/GetSettings() see in Lua),
    // stored in their own INI file, separate from ModLoader.ini (enabled state
    // and load order) and from the game's save system.
    //
    // File format: one section per mod file name (normalized to lowercase),
    // one "key=value" line per setting. Values stay textual; the Lua bridge
    // converts them to number/boolean/string exactly like the launcher.
    //
    // Mods are isolated by section: a mod can only read and write its own
    // values. The file is written atomically (temporary file + rename), the
    // same mechanism ModLoader.ini uses.
    class ModConfiguration
    {
    public:
        ModConfiguration();

        // Process-wide store used by the Lua mod context. The game wires its
        // path during MobileModLoader::Initialize; tests may replace the file.
        static ModConfiguration& GetInstance();

        // Loads the INI at `path`. A missing file is not an error (an empty
        // store is returned so Save() can create it). Returns false only when
        // the file exists but cannot be read.
        bool Load( const std::string& path );
        bool Save();

        // Exact per-mod value, if the user set one. Keys are matched
        // case-insensitively.
        bool GetValue( const std::string& modFileName,
                       const std::string& key,
                       std::string& value ) const;
        // Stores `value` for one mod. Returns true when anything changed.
        bool SetValue( const std::string& modFileName,
                       const std::string& key,
                       const std::string& value );
        bool RemoveValue( const std::string& modFileName,
                          const std::string& key );
        // Every stored value of one mod, in key order.
        void GetValues(
            const std::string& modFileName,
            std::vector< std::pair< std::string, std::string > >& values ) const;

        std::string GetPath() const;
        bool HasStorage() const;
        bool IsDirty() const;
        unsigned long long GetRevision() const;

        // Mod file names map to sections; keys are trimmed and lowercased.
        static std::string NormalizeKey( const std::string& key );

    private:
        typedef std::map< std::string, std::string > ValueMap;

        const ValueMap* FindMod( const std::string& modFileName ) const;
        ValueMap& FindOrCreateMod( const std::string& modFileName );

        // The UI thread writes settings while RAD's drive thread reads them
        // from Lua handlers, so every access is serialized.
        mutable std::mutex m_Mutex;
        std::string m_Path;
        std::map< std::string, ValueMap > m_Values; // mod -> key -> value
        unsigned long long m_Revision;
        bool m_Dirty;
    };
}

#endif // MOBILE_MOD_LOADER_MOD_CONFIGURATION_H
