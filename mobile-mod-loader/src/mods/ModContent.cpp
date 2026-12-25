#include "ModContent.h"

#include "archive/LspaArchive.h"
#include "compat/CapabilityRegistry.h"
#include "metadata/IniFile.h"
#include "util/PathUtils.h"

#include <algorithm>
#include <map>
#include <set>

namespace MobileModLoader
{
    namespace
    {
        const std::size_t kMaxIniSize = 1024 * 1024; // 1 MiB
        const std::size_t kMaxHackFiles = 64;
        const std::size_t kMaxCustomTextFiles = 16;

        bool IsHackIniPath( const std::string& path )
        {
            const std::string lower = PathUtils::ToLowerAscii( path );
            if( lower == "meta.ini" || lower == "customfiles.ini" )
            {
                return false;
            }
            if( lower.find( '/' ) != std::string::npos )
            {
                return false;
            }
            const bool isIni =
                lower.size() > 4 &&
                lower.compare( lower.size() - 4, 4, ".ini" ) == 0;
            const bool isXml =
                lower.size() > 4 &&
                lower.compare( lower.size() - 4, 4, ".xml" ) == 0;
            return isIni || isXml;
        }

        bool CompareEntries( const ModFileEntry& a, const ModFileEntry& b )
        {
            if( a.normalizedKey != b.normalizedKey )
            {
                return a.normalizedKey < b.normalizedKey;
            }
            if( a.sourceRank != b.sourceRank )
            {
                return a.sourceRank < b.sourceRank;
            }
            return a.archiveEntryPath < b.archiveEntryPath;
        }

        bool IsRewardScriptPath( const std::string& virtualPath )
        {
            const std::string key = PathUtils::ToLowerAscii( virtualPath );
            return key == "scripts/missions/rewards.mfk" ||
                   key == "scripts/missions/e3rwrds.mfk";
        }

        // Paths whose content would reach engine structures that are not
        // ready yet. The reward script registers new merchandise, which can
        // overflow fixed arrays (see MAX_INVENTORY, skin gallery and preview).
        bool IsBlockedContent( const std::string& virtualPath,
                               const CapabilityRegistry& capabilities,
                               std::string& reason )
        {
            reason.clear();
            if( IsRewardScriptPath( virtualPath ) )
            {
                if( !capabilities.IsRewardContentAvailable() )
                {
                    reason = "reward limits not implemented yet";
                    return true;
                }
            }
            return false;
        }
        // Static classification of archive paths. Only Unknown activates a
        // finding; recognized roots keep falling through to the existing
        // branches so mounting/counters/warnings stay unchanged.
        enum class ContentHandling
        {
            MountedGameFile,
            LuaNamespaceOnly,
            LoaderConsumed,
            TextOverrideFile,
            MetadataOnly,
            LuaInitFile,
            HackConfigFile,
            ProtectedMarker,
            KnownIgnored,
            Unknown
        };

        enum class ContentMatch
        {
            Exact,
            Prefix
        };

        struct ContentRootRule
        {
            ContentMatch match;
            const char* value;
            ContentHandling handling;
        };

        const ContentRootRule kContentRootRules[] =
        {
            { ContentMatch::Exact, "meta.ini", ContentHandling::MetadataOnly },
            { ContentMatch::Exact, "customfiles.ini", ContentHandling::LoaderConsumed },
            { ContentMatch::Exact, "customtext.ini", ContentHandling::TextOverrideFile },
            { ContentMatch::Exact, "customfiles.lua", ContentHandling::LuaInitFile },
            { ContentMatch::Exact, "data1", ContentHandling::ProtectedMarker },
            { ContentMatch::Exact, "data2", ContentHandling::ProtectedMarker },
            { ContentMatch::Prefix, "customtext/", ContentHandling::TextOverrideFile },
            { ContentMatch::Prefix, "resources/", ContentHandling::LuaNamespaceOnly },
            { ContentMatch::Prefix, "customfiles/", ContentHandling::MountedGameFile },
            { ContentMatch::Prefix, "additionalfiles/", ContentHandling::MountedGameFile },
            { ContentMatch::Prefix, "icons/", ContentHandling::KnownIgnored }
        };

        ContentHandling ClassifyContentPath( const std::string& path )
        {
            const std::string lower = PathUtils::ToLowerAscii( path );
            for( std::size_t i = 0;
                 i < sizeof( kContentRootRules ) / sizeof( kContentRootRules[ 0 ] );
                 ++i )
            {
                const ContentRootRule& rule = kContentRootRules[ i ];
                const std::string value( rule.value );
                if( rule.match == ContentMatch::Exact )
                {
                    if( lower == value )
                    {
                        return rule.handling;
                    }
                }
                else if( lower.size() >= value.size() &&
                         lower.compare( 0, value.size(), value ) == 0 )
                {
                    return rule.handling;
                }
            }
            if( IsHackIniPath( path ) )
            {
                return ContentHandling::HackConfigFile;
            }
            return ContentHandling::Unknown;
        }

        void AddContentFinding( ModContent& content, ContentFindingCode code,
                                ContentFindingSeverity severity,
                                const std::string& path,
                                const std::string& message,
                                bool legacyWarning )
        {
            if( legacyWarning )
            {
                content.warnings.push_back( message );
            }
            for( std::size_t i = 0; i < content.findings.size(); ++i )
            {
                const ContentFinding& existing = content.findings[ i ];
                if( existing.code == code && existing.severity == severity &&
                    existing.path == path && existing.message == message )
                {
                    return;
                }
            }
            ContentFinding finding;
            finding.code = code;
            finding.severity = severity;
            finding.path = path;
            finding.message = message;
            content.findings.push_back( finding );
        }

    }

    bool ModContentLoader::Load( const ModInfo& mod, ModContent& content, std::string& error )
    {
        content = ModContent();
        error.clear();

        if( !mod.valid )
        {
            error = "invalid mod";
            return false;
        }

        content.modFileName = mod.fileName;
        content.internalName = mod.metadata.internalName;
        content.archivePath = mod.archivePath;

        LspaArchive archive;
        if( !archive.Open( mod.archivePath, error ) )
        {
            return false;
        }

        const LspaArchive::Entry* customFilesIni = NULL;
        bool hasData1 = false;
        bool hasData2 = false;
        bool hasCustomFiles = false;
        std::set< std::string > seen; // "<root>|<key>"
        const CapabilityRegistry& capabilities = CapabilityRegistry::GetInstance();
        const std::vector< LspaArchive::Entry >& entries = archive.GetEntries();
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            std::string path;
            if( !PathUtils::NormalizeVirtualPath( entries[ i ].path, path ) )
            {
                AddContentFinding( content,
                                   ContentFindingCode::UnsafeArchivePath,
                                   ContentFindingSeverity::Warning,
                                   entries[ i ].path,
                                   "unsafe archive path ignored: " + entries[ i ].path,
                                   true );
                continue;
            }

            const ContentHandling handling = ClassifyContentPath( path );
            if( handling == ContentHandling::Unknown )
            {
                AddContentFinding( content,
                                   ContentFindingCode::UnknownRoot,
                                   ContentFindingSeverity::Warning,
                                   entries[ i ].path,
                                   "unknown mod content root ignored: " + entries[ i ].path,
                                   false );
                continue;
            }
            if( handling == ContentHandling::KnownIgnored )
            {
                continue;
            }

            ModSourceRoot root = ModSourceRoot::CustomFiles;
            std::size_t prefixLength = 0;
            if( PathUtils::StartsWithCaseInsensitive( path, "CustomFiles/" ) )
            {
                hasCustomFiles = true;
                prefixLength = 12; // strlen("CustomFiles/")
            }
            else if( PathUtils::StartsWithCaseInsensitive( path, "AdditionalFiles/" ) )
            {
                root = ModSourceRoot::AdditionalFiles;
                prefixLength = 16; // strlen("AdditionalFiles/")
                ++content.additionalFiles;
            }
            else if( PathUtils::ToLowerAscii( path ) == "customtext.ini" )
            {
                // Root-level CustomText.ini (More Costumes, Homer packs, ...)
                // uses the same [CustomText] / scoped sections as the
                // CustomText/ folder; it is read for text overrides and
                // never mounted into the game file system.
                if( content.customTextFiles.size() >= kMaxCustomTextFiles )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextLimit,
                        ContentFindingSeverity::Warning, path,
                        "too many CustomText files; ignored: " + path, true );
                    continue;
                }
                if( entries[ i ].size > kMaxIniSize )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextTooLarge,
                        ContentFindingSeverity::Warning, path,
                        "CustomText file is too large (limit 1 MiB): " + path, true );
                    continue;
                }
                std::vector< unsigned char > raw;
                std::string readError;
                if( !archive.ReadFile( entries[ i ].path, raw, kMaxIniSize, readError ) )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextUnreadable,
                        ContentFindingSeverity::Warning, path,
                        "CustomText file could not be read: " + path + " (" + readError + ")", true );
                    continue;
                }
                ModHackFile text;
                text.name = path;
                text.text.assign( raw.begin(), raw.end() );
                content.customTextFiles.push_back( text );
                continue;
            }
            else if( PathUtils::StartsWithCaseInsensitive( path, "CustomText/" ) )
            {
                // Language text overrides are read for the engine lookup and
                // never mounted into the game file system.
                if( content.customTextFiles.size() >= kMaxCustomTextFiles )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextLimit,
                        ContentFindingSeverity::Warning, path,
                        "too many CustomText files; ignored: " + path, true );
                    continue;
                }
                if( entries[ i ].size > kMaxIniSize )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextTooLarge,
                        ContentFindingSeverity::Warning, path,
                        "CustomText file is too large (limit 1 MiB): " + path, true );
                    continue;
                }
                std::vector< unsigned char > raw;
                std::string readError;
                if( !archive.ReadFile( entries[ i ].path, raw, kMaxIniSize, readError ) )
                {
                    AddContentFinding(
                        content, ContentFindingCode::CustomTextUnreadable,
                        ContentFindingSeverity::Warning, path,
                        "CustomText file could not be read: " + path + " (" + readError + ")", true );
                    continue;
                }
                ModHackFile text;
                text.name = path;
                text.text.assign( raw.begin(), raw.end() );
                content.customTextFiles.push_back( text );
                continue;
            }
            else if( PathUtils::StartsWithCaseInsensitive( path, "Resources/" ) )
            {
                ++content.resourceFiles;
                continue;
            }
            else if( PathUtils::ToLowerAscii( path ) == "customfiles.ini" )
            {
                customFilesIni = &entries[ i ];
                continue;
            }
            else if( PathUtils::ToLowerAscii( path ) == "data1" )
            {
                hasData1 = true;
                continue;
            }
            else if( PathUtils::ToLowerAscii( path ) == "data2" )
            {
                hasData2 = true;
                continue;
            }
            else if( IsHackIniPath( path ) )
            {
                // Root-level hack INI (CustomLicenseScreenTime.ini,
                // CustomTriggerActions.ini, ...). It is read for the
                // engine-facing hack settings and never mounted.
                if( content.hackFiles.size() >= kMaxHackFiles )
                {
                    AddContentFinding(
                        content, ContentFindingCode::HackFileLimit,
                        ContentFindingSeverity::Warning, path,
                        "too many hack INI files; ignored: " + path, true );
                    continue;
                }
                if( entries[ i ].size > kMaxIniSize )
                {
                    AddContentFinding(
                        content, ContentFindingCode::HackFileTooLarge,
                        ContentFindingSeverity::Warning, path,
                        "hack INI is too large (limit 1 MiB): " + path, true );
                    continue;
                }
                std::vector< unsigned char > raw;
                std::string readError;
                if( !archive.ReadFile( entries[ i ].path, raw, kMaxIniSize, readError ) )
                {
                    AddContentFinding(
                        content, ContentFindingCode::HackFileUnreadable,
                        ContentFindingSeverity::Warning, path,
                        "hack INI could not be read: " + path + " (" + readError + ")", true );
                    continue;
                }
                ModHackFile hack;
                hack.name = path;
                hack.text.assign( raw.begin(), raw.end() );
                content.hackFiles.push_back( hack );
                continue;
            }
            else
            {
                continue;
            }

            const std::string virtualPath = path.substr( prefixLength );
            std::string normalized;
            if( !PathUtils::NormalizeVirtualPath( virtualPath, normalized ) )
            {
                AddContentFinding(
                    content, ContentFindingCode::UnsafeVirtualPath,
                    ContentFindingSeverity::Warning, entries[ i ].path,
                    "unsafe mod path ignored: " + entries[ i ].path, true );
                continue;
            }
            const std::string key = PathUtils::ToLowerAscii( normalized );

            // One entry per root and key: different roots stay as separate
            // candidates so precedence can decide the winner.
            if( !seen.insert( std::to_string( static_cast< int >( root ) ) + "|" + key )
                     .second )
            {
                AddContentFinding(
                    content, ContentFindingCode::DuplicateModPath,
                    ContentFindingSeverity::Warning, normalized,
                    "duplicate mod path ignored: " + normalized, true );
                continue;
            }

            std::string blockReason;
            if( IsRewardScriptPath( normalized ) )
            {
                // Keep the script for the reward catalog even though it is
                // blocked from mounting until the limits are safe. A missing
                // entry is normal; an oversized or unreadable one is not.
                if( entries[ i ].size > kMaxRewardScriptSize )
                {
                    if( content.rewardScriptInfo.status != RewardScriptStatus::ReadError )
                    {
                        content.rewardScriptInfo.status = RewardScriptStatus::TooLarge;
                    }
                    content.rewardScriptInfo.error =
                        "reward script is too large (limit 1 MiB): " + path;
                    AddContentFinding(
                        content, ContentFindingCode::RewardScriptTooLarge,
                        ContentFindingSeverity::Warning, path,
                        content.rewardScriptInfo.error, true );
                }
                else
                {
                    std::vector< unsigned char > raw;
                    std::string readError;
                    if( archive.ReadFile( entries[ i ].path, raw, kMaxRewardScriptSize,
                                          readError ) )
                    {
                        ModScriptFile script;
                        script.archiveEntryPath = path;
                        script.sourceRoot = root;
                        script.text.assign( raw.begin(), raw.end() );
                        content.rewardScripts.push_back( script );
                        if( content.rewardScriptInfo.status == RewardScriptStatus::Absent )
                        {
                            content.rewardScriptInfo.status = RewardScriptStatus::Readable;
                        }
                    }
                    else
                    {
                        content.rewardScriptInfo.status = RewardScriptStatus::ReadError;
                        content.rewardScriptInfo.error =
                            "reward script could not be read: " + readError;
                        AddContentFinding(
                            content, ContentFindingCode::RewardScriptUnreadable,
                            ContentFindingSeverity::Warning, path,
                            content.rewardScriptInfo.error, true );
                    }
                }
            }
            if( IsBlockedContent( normalized, capabilities, blockReason ) )
            {
                ++content.blockedFiles;
                AddContentFinding(
                    content, ContentFindingCode::BlockedContent,
                    ContentFindingSeverity::Warning, entries[ i ].path,
                    "blocked content: " + entries[ i ].path + " (" + blockReason + ")", true );
                continue;
            }

            ModFileEntry file;
            file.virtualPath = normalized;
            file.normalizedKey = key;
            file.archiveEntryPath = path;
            file.size = entries[ i ].size;
            file.offset = entries[ i ].offset;
            file.sourceRoot = root;
            file.sourceRank = ModSourceRank( root );
            content.files.push_back( file );
        }

        // The launcher's protection rewrites the archive as
        // Meta.ini + Data1 (encrypted directory) + Data2 (encrypted LSPA).
        if( ( hasData1 || hasData2 ) && !hasCustomFiles )
        {
            content.protectedMod = true;
            content.protectionReason =
                "Mod protegido contra decompilacion (Data1/Data2): "
                "no compatible con v0.7.0";
            AddContentFinding(
                content, ContentFindingCode::ProtectedArchive,
                ContentFindingSeverity::Error, content.archivePath,
                content.protectionReason, true );
            content.files.clear();
            content.rewardScripts.clear();
            content.rewardScriptInfo = RewardScriptInfo();
            content.pathRedirects.clear();
            content.pathHandlers.clear();
            content.hackFiles.clear();
            content.customTextFiles.clear();
        }

        if( customFilesIni != NULL )
        {
            content.hasCustomFilesIni = true;
            std::vector< unsigned char > raw;
            std::string readError;
            if( !archive.ReadFile( customFilesIni->path, raw, kMaxIniSize, readError ) )
            {
                AddContentFinding(
                    content, ContentFindingCode::CustomFilesIniUnreadable,
                    ContentFindingSeverity::Warning, customFilesIni->path,
                    "CustomFiles.ini could not be read: " + readError, true );
            }
            else
            {
                IniFile ini;
                ini.Parse( std::string( raw.begin(), raw.end() ) );
                const std::vector< IniFile::Entry >& iniEntries = ini.GetEntries();
                for( std::size_t i = 0; i < iniEntries.size(); ++i )
                {
                    const std::string section =
                        PathUtils::ToLowerAscii( iniEntries[ i ].section );
                    if( section == "pathredirections" )
                    {
                        ModPathRedirect redirect;
                        redirect.gamePath = iniEntries[ i ].key;
                        redirect.targetPath = iniEntries[ i ].value;
                        if( !PathUtils::NormalizeVirtualPath( redirect.gamePath,
                                                              redirect.normalizedPath ) )
                        {
                            AddContentFinding(
                                content,
                                ContentFindingCode::UnsafeCustomFilesRedirect,
                                ContentFindingSeverity::Warning,
                                customFilesIni->path,
                                "unsafe CustomFiles.ini redirect ignored: " +
                                redirect.gamePath, true );
                            continue;
                        }
                        content.pathRedirects.push_back( redirect );
                        continue;
                    }
                    if( section != "pathhandlers" )
                    {
                        continue;
                    }

                    ModPathHandler handler;
                    handler.gamePath = iniEntries[ i ].key;
                    handler.luaScript = iniEntries[ i ].value;
                    if( !PathUtils::NormalizeVirtualPath( handler.gamePath,
                                                          handler.normalizedPath ) )
                    {
                        AddContentFinding(
                            content,
                            ContentFindingCode::UnsafeCustomFilesHandler,
                            ContentFindingSeverity::Warning,
                            customFilesIni->path,
                            "unsafe CustomFiles.ini path ignored: " + handler.gamePath, true );
                        continue;
                    }
                    content.pathHandlers.push_back( handler );
                }
                // Redirect entries are resolved at file-open time by
                // ModRedirectMap; handler scripts run through the Lua runtime.
                // Nothing else to mount here.
            }
        }

        std::sort( content.files.begin(), content.files.end(), CompareEntries );
        return true;
    }
}
