#ifndef MOBILE_MOD_LOADER_H
#define MOBILE_MOD_LOADER_H

//=============================================================================
// Mobile Mod Loader - public API
//
// This header is the only entry point the game code should include. It must
// stay free of game/RAD headers so the module remains isolated from the
// original engine sources.
//=============================================================================

#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct SDL_Window;

namespace MobileModLoader
{
    // One [Setting] block of a mod's Meta.ini. `type` is the launcher's
    // widget type (TickBox, MultipleChoice, Label, ...); `options` keeps the
    // Option= lines in order; `defaultValue` is the raw Default= value.
    struct ModSettingDefinition
    {
        ModSettingDefinition();

        std::string name;
        std::string type;
        std::string title;
        std::string defaultValue;
        std::vector< std::string > options;
        // Number widgets: Meta.ini Min=/Max=/Integer= values. Bounds are
        // optional; the UI applies broad defaults when absent.
        float minimumValue;
        float maximumValue;
        bool hasMinimum;
        bool hasMaximum;
        bool integerOnly;

        // The launcher only exposes value widgets to scripts.
        bool IsEditable() const;

        // Value before the user chooses anything, in the textual form the
        // Lua bridge converts (numbers, "true"/"false", strings). Returns
        // false for widgets without a value (Label, ...). Rules:
        //  - Default= present: used as-is; TickBox normalizes it to
        //    "true"/"false" (anything but 0/false is checked).
        //  - otherwise TickBox -> "false", MultipleChoice -> "0" (first
        //    option). These two fallbacks are inferred from the Meta.ini
        //    format, not read from the launcher.
        bool ResolveDefault( std::string& value ) const;
    };

    // Known Meta.ini keys preserved as typed declarations. Unknown keys and
    // future Mobile Mod Loader extension keys do not become declarations.
    enum class ModDeclarationKind
    {
        RequiredHack,
        OptionalHack,
        RequiredMod,
        ConflictingMod,
        ConflictingHack,
        SupportedMod,
        RequiredFramework,
        OptionalFramework,
        RequiredLauncher,
        UnsupportedLauncher,
        Exclusive,
        ForceOverride,
        IgnoreConflicts,
        Main,
        Framework
    };

    // One known key occurrence from Meta.ini, in file order. `sectionIndex`
    // is the IniFile section-header index; the global order is the position
    // of this element in ModMetadata.declarations.
    struct ModDeclaration
    {
        ModDeclaration()
            : kind( ModDeclarationKind::RequiredHack ), sectionIndex( 0 )
        {
        }

        // Derived helper: [Miscellaneous] is the canonical launcher section.
        bool IsMiscellaneousSection() const;

        ModDeclarationKind kind;
        std::string value;   // raw value as read by IniFile (trimmed)
        std::string section; // original section text
        unsigned int sectionIndex;
    };

    // Metadata read from a mod's Meta.ini. Fields are empty when the mod does
    // not provide them; an incomplete Meta.ini is not an error.
    struct ModMetadata
    {
        std::string name;
        std::string author;
        std::string version;
        std::string description;
        std::string internalName;
        // [Miscellaneous] CommandLine: options the mod wants the game to run
        // with (for example "SPEEDOMETER"). Applied at startup.
        std::string commandLine;
        // [Setting] blocks, in file order. Used to give Lua GetSetting() its
        // default values when the user has not chosen anything yet.
        std::vector< ModSettingDefinition > settings;
        // Known dependency/relationship/launcher/flag declarations from every
        // Meta.ini section, in the global order returned by IniFile.
        std::vector< ModDeclaration > declarations;
    };

    // How much of a mod's declared feature set the current build can honor.
    enum class ModCompatibility
    {
        Compatible,
        Partial
    };

    // Capabilities declared by a mod's Meta.ini plus the loader's verdict.
    // A partial mod is still listed and its safe content is mounted; the
    // reason explains what is missing.
    struct ModCapabilities
    {
        ModCapabilities()
            : compatibility( ModCompatibility::Compatible )
        {
        }

        std::vector< std::string > requiredHacks;
        // OptionalHack entries are activated when the hack is available, like
        // the launcher does, but never block compatibility if it is missing.
        std::vector< std::string > optionalHacks;
        std::vector< std::string > requiredMods;
        std::vector< std::string > conflictingMods;
        ModCompatibility compatibility;
        std::string compatibilityReason;
    };

    // How much of a mod's reward scripts could be read.
    enum class RewardScriptStatus
    {
        Absent,    // no reward script in the archive
        Unchecked, // present but not read yet (scan)
        Readable,  // read successfully
        TooLarge,  // exceeds kMaxRewardScriptSize
        ReadError  // exists but could not be read
    };

    struct RewardScriptInfo
    {
        RewardScriptInfo()
            : status( RewardScriptStatus::Absent )
        {
        }
        RewardScriptStatus status;
        std::string error;
    };

    // One .lmlm archive found in the mods directory. Valid archives are
    // exposed through ModManager::GetMods(); rejected ones through
    // ModManager::GetInvalidMods(), with the reason in `error`.
    struct ModInfo
    {
        std::string archivePath;
        std::string fileName;
        ModMetadata metadata;
        ModCapabilities capabilities;
        RewardScriptInfo rewardScripts;
        bool valid;
        bool enabled; // persisted preference; not "loaded"
        bool hasRewardScript; // provides scripts/missions/rewards.mfk
        std::string error;
    };

    class ModSettings;

    // Scans a mods directory and keeps valid and invalid .lmlm files apart.
    // The future Android UI should query this class instead of touching the
    // filesystem or the LSPA parser directly.
    class ModManager
    {
    public:
        static ModManager& GetInstance();

        ModManager();
        ~ModManager();

        // Directory to scan. Not set by default.
        void SetModsDirectory( const std::string& directory );
        const std::string& GetModsDirectory() const;

        // Re-scans the configured directory. Returns false when the directory
        // cannot be read; in that case both lists are left empty.
        // Refresh() is the explicit user "Actualizar" scan: it marks the next
        // VFS build as a forced digest rehash (ignoring the persisted cache).
        bool Refresh();

        // Automatic scan used on application startup: rescans the directory
        // and metadata, but the next VFS build reuses the persistent digest
        // cache whenever the archive stat key is unchanged.
        bool RefreshAutomatic();

        const std::vector< ModInfo >& GetMods() const;
        const std::vector< ModInfo >& GetInvalidMods() const;
        std::size_t GetModCount() const;
        std::size_t GetInvalidModCount() const;

        // Error from the last Refresh() (directory not configured/unreadable).
        // Empty when the scan could run.
        const std::string& GetLastError() const;

        // Enabled/disabled preferences (ModLoader.ini). Invalid mods can
        // never be enabled; a toggle is only kept if it can be persisted.
        bool LoadModSettings( const std::string& path );
        bool SaveModSettings();
        bool HasModSettingsStorage() const;
        const std::string& GetModSettingsPath() const;
        bool SetModEnabled( const std::string& fileName, bool enabled );
        bool IsModEnabled( const std::string& fileName ) const;

        // Sidebar preference ([Interface] CompactSidebar in ModLoader.ini).
        // SetSidebarCompact() persists immediately and rolls back on failure.
        bool IsSidebarCompact() const;
        bool SetSidebarCompact( bool compact );

        // Per-mod dependency/hack/conflict button visibility preference
        // ([Interface] ShowModDependencyButton in ModLoader.ini). Persisted
        // immediately and rolled back on failure.
        bool IsModDependencyButtonVisible() const;
        bool SetModDependencyButtonVisible( bool visible );

        // Mod Loader UI language ([Interface] Language=es|en|fr|pt|de).
        // Loading settings applies the stored language globally. SetUiLanguage()
        // persists immediately, applies it and rolls back on failure.
        const std::string& GetUiLanguage() const;
        bool SetUiLanguage( const std::string& code );

        // Built-in launcher hacks persisted in ModLoader.ini ([Hacks] and
        // [HackOptions]). Set* methods persist immediately.
        bool IsBuiltinHackEnabled( const std::string& id,
                                   bool defaultValue = false ) const;
        bool SetBuiltinHackEnabled( const std::string& id, bool enabled );
        bool GetBuiltinHackOption( const std::string& id, const std::string& key,
                                   std::string& value ) const;
        bool SetBuiltinHackOption( const std::string& id, const std::string& key,
                                   const std::string& value );
        const ModSettings* GetSettings() const { return m_Settings; }

        // Applies reward-script readability results from the VFS build to the
        // matching ModInfo entries (UI thread only).
        void ApplyRewardScriptStatuses(
            const std::map< std::string, RewardScriptInfo >& statuses );

        // Load order: last enabled mod has the highest VFS priority.
        const std::vector< std::string >& GetLoadOrder() const;
        bool SetLoadOrder( const std::vector< std::string >& order );
        std::vector< std::string > GetEffectiveLoadOrder() const;
        unsigned long long GetSettingsRevision() const;
        unsigned long long GetScanGeneration() const;
        bool GetScanForcesRehash() const;

    private:
        ModManager( const ModManager& ) = delete;
        ModManager& operator=( const ModManager& ) = delete;

        bool Scan( bool forceRehash );

        // Re-evaluates hack/mod/conflict compatibility for every known mod.
        // Cheap (no file I/O); called after a scan and after enabling or
        // disabling a mod so the state never goes stale.
        void RecomputeCapabilities();

        std::string m_ModsDirectory;
        std::vector< ModInfo > m_Mods;
        std::vector< ModInfo > m_InvalidMods;
        std::string m_LastError;
        ModSettings* m_Settings;
        unsigned long long m_ScanGeneration;
        bool m_ScanForcesRehash;
    };

    // Initializes the module. Idempotent: calling it more than once is safe
    // and returns true without redoing work. `window` is the SDL window used
    // by the optional UI; it may be NULL on non-Android builds.
    bool Initialize( SDL_Window* window = NULL );

    // Reads a property from a hack INI provided by an enabled mod (for
    // example CustomLicenseScreenTime.ini). Enabled mods are searched from
    // highest to lowest load priority; section and key are case-insensitive.
    // Returns false when no mod provides the property.
    bool GetHackSetting( const std::string& iniFile,
                         const std::string& section,
                         const std::string& key,
                         std::string& value );

    // Strict boolean hack setting: "1", "true", "yes", "on" (case-insensitive)
    // are true; "0", "false", "no", "off" are false. Other values fail.
    bool GetHackSettingBool( const std::string& iniFile,
                             const std::string& section,
                             const std::string& key,
                             bool& value );

    // One entry of a root hack configuration file (INI or XML stored as a
    // hack file by ModContent). Used by multi-entry hacks such as
    // CustomDialogueCharacterCodes.ini and CustomLimits.ini.
    struct ModHackEntry
    {
        std::string section;
        std::string key;
        std::string value;
        // 0-based index of the section header this entry belongs to; lets
        // consumers group repeated sections such as [FakeWheel].
        unsigned int sectionIndex;
        ModHackEntry() : sectionIndex( 0 ) {}
    };

    // One mod's copy of a root hack file. Highest load priority comes first
    // in GetHackFileSources(); the archive entry path and raw text are kept
    // without parsing, merging or extraction.
    struct ModHackFileSource
    {
        std::string modFileName;
        std::string archiveEntryPath;
        std::string text;
    };

    // Raw text of a root hack file provided by the highest-priority enabled
    // mod. Returns false when no enabled mod provides the file. An empty file
    // still returns true with empty `contents`.
    bool GetHackFileText( const std::string& fileName,
                          std::string& contents );

    // All copies of a root hack file from the enabled mods in the published
    // snapshot, ordered from highest to lowest load priority. Returns false
    // when no enabled mod provides the file. Existing GetHackFileText,
    // GetHackEntries and GetMergedHackEntries APIs are unchanged.
    bool GetHackFileSources( const std::string& fileName,
                             std::vector< ModHackFileSource >& sources );

    // Game-side file transformer used by audio format hacks (Ogg Vorbis): when
    // a mod provides a .ogg for a requested .rsd, RAD's VFS source asks the
    // hook to convert the raw bytes into the requested format. Kept as a hook
    // so the loader stays free of codec dependencies.
    typedef bool (*ModFileTransformHook)(
        const std::string& gamePath,
        const std::string& requestedFormat,
        const std::vector< unsigned char >& input,
        std::string& output );
    void SetModFileTransformHook( ModFileTransformHook hook );

    // Raw bytes of the file a path resolves to in the current mod snapshot
    // (custom files roots only). Returns false when no mod provides it.
    bool ReadModFileBytes( const std::string& gamePath,
                           std::vector< unsigned char >& bytes,
                           std::size_t maximumSize = 8u * 1024u * 1024u );

    // Parsed entries of a root hack INI provided by the highest-priority
    // enabled mod. Returns false when no enabled mod provides the file.
    bool GetHackEntries( const std::string& iniFile,
                         std::vector< ModHackEntry >& entries );

    // Same, but merges every enabled mod's copy of the file by
    // (section, key): later/higher-priority mods override duplicate keys while
    // keys only present in lower-priority mods are kept. Used by additive
    // configuration files shared by several mods (for example
    // CustomDialogueCharacterCodes.ini in FCM and More Costumes).
    bool GetMergedHackEntries( const std::string& iniFile,
                               std::vector< ModHackEntry >& entries );

    // Text override from a mod's CustomText/<language>.ini. `language` is the
    // file stem ("English", "French", "German", "Spanish"), case-insensitive.
    // Enabled mods are searched from highest to lowest load priority. Values
    // are returned as UTF-8 with the INI escapes (\" and \\) resolved.
    bool GetCustomTextOverride( const std::string& language,
                                const std::string& key,
                                std::string& value );

    // Scoped override: mission > level > global. Levels and missions are
    // 1-based (CustomTextL1, CustomTextL1M2, CustomText). Passing 0 for a
    // scope skips that section and its narrower scopes.
    bool GetCustomTextOverrideForScope( const std::string& language,
                                        int levelNumber, int missionNumber,
                                        const std::string& key,
                                        std::string& value );

    // Space-joined CommandLine options requested by the enabled mods, in
    // load order and without duplicates. Empty when no mod requests any.
    std::string GetModCommandLine();

    // Strict numeric hack setting: the whole value must be a finite number
    // and is clamped to [minimum, maximum].
    bool GetHackSettingFloat( const std::string& iniFile,
                              const std::string& section,
                              const std::string& key,
                              float minimum, float maximum,
                              float& value );

    // Per-level helper: reads key "<levelIndex + keyOffset>" from a hack INI
    // section. The launcher numbers CustomHeadlights levels 8 (L1) to 14 (L7).
    bool GetHackLevelSetting( const std::string& iniFile,
                              const std::string& section,
                              int levelIndex, int keyOffset,
                              float minimum, float maximum,
                              float& value );

    // True when at least one enabled valid mod lists `hack` in its
    // RequiredHack or OptionalHack entries (for hacks that have no
    // configuration file, such as DynamicTreeNodeEntityLimits and
    // AdditionalScriptFunctionality; OptionalHack is how the launcher requests
    // hacks such as RestoreWaspDestroyDialog without making them mandatory).
    bool IsHackRequestedByEnabledMod( const std::string& hack );

    // True when at least one enabled valid mod declares a hack whose
    // registered dependency chain (RequiredHack graph) reaches `hack`. This
    // covers capability hacks such as CustomSaveData, CustomModSaveData and
    // CustomMainMenuItems which are not named directly in Meta.ini.
    bool IsHackRequiredByEnabledMod( const std::string& hack );

    // Built-in launcher hack toggles/options stored in ModLoader.ini. The
    // game engine queries these through ModHackManager.
    bool IsBuiltinHackEnabled( const std::string& id,
                               bool defaultValue = false );
    bool GetBuiltinHackOption( const std::string& id, const std::string& key,
                               std::string& value );

    // Loads ModLoader.ini before the SDL window is created (needed for e.g.
    // MSAA attributes). Safe to call repeatedly; Initialize() loads it again.
    bool LoadHackSettingsEarly();

    // Monotonic revision of the published mod content. Changes when a new
    // snapshot is published; caches that depend on mod content compare it.
    unsigned long long GetModContentRevision();

    // Sound resource lockdown keeps only RAD's 32-bit case-insensitive path
    // keys, and streamed/non-streamed sounds are opened with the string form
    // "0x<hash>" instead of the original path. Registering key -> original
    // path lets the RAD VFS source resolve those opens so mod-provided audio,
    // CustomFiles redirects/handlers and audio-format conversions apply.
    void RegisterSoundResourcePath( unsigned int key,
                                    const std::string& path );
    bool ResolveRadSoundPath( const std::string& radPath, std::string& path );

    // True when `gamePath` resolves to a file in the current enabled-mod
    // snapshot or in the base game root (loose file or entry inside a root
    // cement/RCF archive). Used by engine code that must register optional
    // assets (for example the localized/English dialogue RCFs) without
    // triggering RAD's FileNotFound error path.
    bool GameFileExists( const std::string& gamePath );

    // Active game language as the one-letter code used by the launcher and
    // mod scripts ("E", "F", "G" or "S"). The game calls SetGameLanguage()
    // whenever the text language changes (CGuiTextBible), so Lua's
    // GetGameLanguage() always reflects the language the engine is using.
    // Defaults to "E", matching CGuiTextBible's initial language.
    void SetGameLanguage( const std::string& code );
    std::string GetGameLanguage();

    // Game-state callbacks for launcher Lua functions such as GetCurrentCar,
    // GetCoins, IsLevelMissionCompleted, or SetCustomSaveDataValue. The
    // loader stays independent from the engine: the game registers these
    // callbacks during boot and Lua uses safe defaults when they are absent
    // (for example in host tests). Null callbacks are ignored.
    struct LuaGameHooks
    {
        LuaGameHooks();

        std::string ( *getCurrentCar )();
        int ( *getCurrentLevel )();
        int ( *getCurrentMission )();
        std::string ( *getCurrentSkin )();
        int ( *getCoins )();
        int ( *getHighestLevelMission )();
        int ( *getLevelNumSkinsPurchased )( int level );
        int ( *getLevelNumCarsPurchased )( int level );
        int ( *getLevelNumGagsCompleted )( int level );
        int ( *getLevelNumWaspsDestroyed )( int level );
        bool ( *isLevelMissionCompleted )( int level, int mission );
        bool ( *isLevelFMVUnlocked )( int level );
        bool ( *isLevelBonusMissionCompleted )( int level );
        bool ( *isLevelStreetRaceCompleted )( int level, int race );
        bool ( *isLevelGagCompleted )( int level, int gag );
        bool ( *isLevelWagerRaceCompleted )( int level, int race );
        int ( *getLevelCount )();
        bool ( *isLevelCardCollected )( int level, int card );
        bool ( *isPersistentObjectDestroyed )( const char* objectName );
        bool ( *isRewardUnlocked )( int level, const char* rewardName );
        bool ( *isCheatEnabled )( const char* cheatName );
        bool ( *getCustomSaveDataValue )( const char* name,
                                          std::string& value );
        void ( *setCustomSaveDataValue )( const char* name,
                                          const std::string& value );
        void ( *getCustomSaveDataValues )(
            std::vector< std::pair< std::string, std::string > >& values );
        void ( *getModsWithCustomSaveData )(
            std::vector< std::string >& names );
    };

    void SetLuaGameHooks( const LuaGameHooks* hooks );
    const LuaGameHooks* GetLuaGameHooks();


    //-------------------------------------------------------------------------
    // Reward sidecar persistence (IncreasedRewardLimits extra purchases)
    //-------------------------------------------------------------------------
    // Save metadata fields copied from SaveGameInfoData; kept plain so the
    // game code does not expose RAD structures to the loader. The sidecar is
    // bound to these fields (weak binding) and never modifies the base save.
    struct RewardSidecarMetadata
    {
        RewardSidecarMetadata();

        unsigned short magicNumber;
        unsigned short year;
        unsigned char month;
        unsigned char day;
        unsigned char hour;
        unsigned char minute;
        unsigned char second;
        unsigned char level;
        unsigned char mission;
        unsigned int fileSize;
    };

    struct RewardPurchaseEntry
    {
        RewardPurchaseEntry();

        int level; // 1..7, as written in BindReward
        std::string name;
        std::string type; // "skin", "car", "fe_toy"
    };

    // Sidecar path for a save file name ("Save1" -> <root>/Save1.mmlext).
    // Empty when SHAR_GAME_ROOT is unavailable or the name is unsafe.
    std::string GetRewardSidecarPath( const std::string& saveFileName );

    // Stable ID of a currently registered mod-provided "forsale" reward.
    // Returns false for rewards from the original game script or for disabled
    // mods: those keep using the legacy CharacterSheet bits.
    bool GetRewardStableIdForPurchase( int level, const std::string& name,
                                       const std::string& type,
                                       std::string& stableId,
                                       std::string& canonicalKey );

    // Writes/merges the sidecar for one save. `previousIdentity` (optional)
    // is the save metadata loaded before this save in the current session and
    // is used to preserve unknown records from disabled/removed mods. Missing
    // or failed sidecars never invalidate the base save.
    bool SaveRewardSidecar( const std::string& saveFileName,
                            const RewardSidecarMetadata& identity,
                            const RewardSidecarMetadata* previousIdentity,
                            const std::vector< RewardPurchaseEntry >& purchased,
                            std::string& message );

    // Loads and validates the sidecar. Returns only records that match a
    // currently registered reward identity; unknown records remain preserved
    // in the file for future sessions.
    bool LoadRewardSidecar( const std::string& saveFileName,
                            const RewardSidecarMetadata& identity,
                            std::vector< RewardPurchaseEntry >& purchased,
                            std::string& message );

    bool DeleteRewardSidecar( const std::string& saveFileName );

    //-------------------------------------------------------------------------
    // Custom save data sidecar (CustomSaveData / CustomModSaveData)
    //-------------------------------------------------------------------------
    // Generic named-string entries stored in <save>.mmldata, bound to the
    // same weak save metadata as the reward sidecar. The sidecar never
    // modifies the base save; each save file has its own sidecar.
    struct CustomSaveDataEntry
    {
        CustomSaveDataEntry();
        CustomSaveDataEntry( const std::string& entryName,
                             const std::string& entryValue );

        std::string name;
        std::string value;
    };

    typedef RewardSidecarMetadata CustomSaveDataMetadata;

    // Sidecar path for a save file name ("Save1" -> <root>/Save1.mmldata).
    std::string GetCustomSaveDataPath( const std::string& saveFileName );

    // Loads/merges entries into the sidecar. Unknown records from previous
    // sessions are preserved; supplied entries replace same-named records.
    // An empty result deletes a stale sidecar. Missing/failed sidecars never
    // invalidate the base save.
    bool SaveCustomSaveData( const std::string& saveFileName,
                             const CustomSaveDataMetadata& identity,
                             const CustomSaveDataMetadata* previousIdentity,
                             const std::vector< CustomSaveDataEntry >& entries,
                             std::string& message );

    // Loads entries bound to this save. Returns false (and clears entries)
    // when the sidecar is missing, corrupt or belongs to another save.
    bool LoadCustomSaveData( const std::string& saveFileName,
                             const CustomSaveDataMetadata& identity,
                             std::vector< CustomSaveDataEntry >& entries,
                             std::string& message );

    bool DeleteCustomSaveData( const std::string& saveFileName );

    // Releases the module state. Safe to call when not initialized.
    void Shutdown();

    // Module version shown by the UI.
    const char* GetVersion();
}

#endif // MOBILE_MOD_LOADER_H
