#ifndef MOBILE_MOD_LOADER_MOD_CONTENT_H
#define MOBILE_MOD_LOADER_MOD_CONTENT_H

#include "MobileModLoader.h"
#include "ModSource.h"

#include <cstddef>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Maximum reward script size read into the catalog (1 MiB). Larger
    // scripts are rejected and the mod is marked as partial instead of being
    // presented as fully compatible.
    const std::size_t kMaxRewardScriptSize = 1024 * 1024;

    // One file provided by a mod, from any of its content roots.
    struct ModFileEntry
    {
        std::string virtualPath;   // display form, '/'-separated
        std::string normalizedKey; // lowercase lookup key
        std::string archiveEntryPath; // full path inside the .lmlm
        unsigned long long size;
        unsigned long long offset; // offset inside the .lmlm archive
        ModSourceRoot sourceRoot;
        int sourceRank; // lower wins inside the same mod
    };

    // One reward script kept for the catalog, even when it is blocked from
    // mounting (the rewards system needs to see every mod's script).
    struct ModScriptFile
    {
        std::string archiveEntryPath;
        ModSourceRoot sourceRoot;
        std::string text;
    };

    // A CustomFiles.ini [PathHandlers] entry. The port runs the script through
    // the Lua runtime when the file is opened; see ModRedirectMap.
    struct ModPathHandler
    {
        std::string gamePath;
        std::string normalizedPath;
        std::string luaScript;
    };

    // A CustomFiles.ini [PathRedirections] entry: an exact source path and its
    // replacement. Both are validated again by ModRedirectMap.
    struct ModPathRedirect
    {
        std::string gamePath;
        std::string normalizedPath;
        std::string targetPath;
    };

    // A hack INI shipped at the root of a mod (CustomLicenseScreenTime.ini,
    // CustomTriggerActions.ini, ...). It is not mounted into the game file
    // system; the port reads it through MobileModLoader::GetHackSetting.
    struct ModHackFile
    {
        std::string name; // root-relative path, as stored in the archive
        std::string text;
    };

    // Structured content facts/diagnostics produced while reading a mod. The
    // severity is technical only; blocking/activation policy is decided later.
    enum class ContentFindingSeverity
    {
        Info,
        Warning,
        Error
    };

    enum class ContentFindingCode
    {
        UnknownRoot,
        MetadataOnly,
        KnownIgnoredEntry,
        LuaNamespaceOnly,
        LuaInitFile,
        TextOverrideFile,
        HackConfigFile,
        MountedGameFile,
        ProtectedArchive,
        UnsafeArchivePath,
        UnsafeVirtualPath,
        DuplicateModPath,
        CustomTextLimit,
        CustomTextTooLarge,
        CustomTextUnreadable,
        HackFileLimit,
        HackFileTooLarge,
        HackFileUnreadable,
        RewardScriptTooLarge,
        RewardScriptUnreadable,
        BlockedContent,
        CustomFilesIniUnreadable,
        UnsafeCustomFilesRedirect,
        UnsafeCustomFilesHandler
    };

    struct ContentFinding
    {
        ContentFinding()
            : code( ContentFindingCode::UnknownRoot ),
              severity( ContentFindingSeverity::Info )
        {
        }

        ContentFindingCode code;
        ContentFindingSeverity severity;
        std::string path;    // archive entry or normalized virtual path
        std::string message; // human-readable explanation
    };

    // Contents of one .lmlm that are relevant to the virtual filesystem.
    // Components that are not part of CustomFiles/ (CustomText.ini,
    // CustomDialogueCharacterCodes.ini, RequiredHack, icons, ...) are
    // intentionally not exposed here.
    struct ModContent
    {
        ModContent()
            : additionalFiles( 0 ),
              resourceFiles( 0 ),
              blockedFiles( 0 ),
              hasCustomFilesIni( false ),
              protectedMod( false )
        {
        }

        std::string modFileName;
        std::string internalName; // Meta.ini InternalName (or empty)
        std::string archivePath;
        // Entries that may be mounted, from every supported root. Conflicts
        // between roots are kept as separate candidates.
        std::vector< ModFileEntry > files;
        std::vector< ModScriptFile > rewardScripts;
        std::vector< ModPathRedirect > pathRedirects;
        std::vector< ModPathHandler > pathHandlers;
        std::vector< ModHackFile > hackFiles;
        // CustomText overrides read through
        // MobileModLoader::GetCustomTextOverride and never mounted:
        // CustomText/<language>.ini, CustomText/CustomText.ini and the
        // root-level CustomText.ini.
        std::vector< ModHackFile > customTextFiles;
        // Legacy free-text mirror kept for compatibility with existing tests
        // and consumers. Existing warnings keep their exact strings here and
        // also get a structured ContentFinding. New findings that were not
        // legacy warnings are stored only in `findings`.
        std::vector< std::string > warnings;
        std::vector< ContentFinding > findings;
        unsigned int additionalFiles; // seen under AdditionalFiles/
        unsigned int resourceFiles;   // seen under Resources/
        unsigned int blockedFiles;    // excluded by capability gates
        bool hasCustomFilesIni;
        // True when the archive uses the launcher's decompilation protection
        // (EncryptionSupport / Data1 / Data2). Such mods are never mounted:
        // v0.7.0 does not decrypt them.
        bool protectedMod;
        std::string protectionReason;
        // Result of reading the reward scripts (Absent, Readable, TooLarge or
        // ReadError) plus a human-readable detail.
        RewardScriptInfo rewardScriptInfo;
    };

    class ModContentLoader
    {
    public:
        // Reads the archive directory and CustomFiles.ini (never extracts file
        // data). Returns false only when the archive cannot be parsed or the
        // mod is invalid; individual unsafe entries become warnings.
        static bool Load( const ModInfo& mod, ModContent& content, std::string& error );
    };
}

#endif // MOBILE_MOD_LOADER_MOD_CONTENT_H
