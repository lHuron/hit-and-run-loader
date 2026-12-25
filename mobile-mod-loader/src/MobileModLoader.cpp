#include "MobileModLoader.h"
#include "Log.h"
#include "compat/HackRegistry.h"
#include "hacks/HackSettings.h"
#include "metadata/IniFile.h"
#include "mods/ModContent.h"
#include "mods/ModScanner.h"
#include "rad/RadSource.h"
#include "settings/ModConfiguration.h"
#include "settings/ModSettings.h"
#include "util/PathUtils.h"
#include "vfs/ModContentRegistry.h"
#include "vfs/VfsSnapshot.h"
#if defined( MML_HAS_SDL_UI )
#include "ui/ModLoaderUi.h"
#include <SDL.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>

namespace
{
    bool sInitialized = false;
    std::mutex sLanguageMutex;
    std::string sGameLanguage = "E";
    std::mutex sFileTransformMutex;
    MobileModLoader::ModFileTransformHook sFileTransformHook = NULL;
    std::mutex sSoundPathMutex;
    std::map< unsigned int, std::string > sSoundResourcePaths;
    MobileModLoader::LuaGameHooks sLuaGameHooks;
}

namespace MobileModLoader
{
    namespace
    {
        std::string ParentDirectory( const std::string& path )
        {
            const std::size_t pos = path.find_last_of( "/\\" );
            if( pos == std::string::npos )
            {
                return std::string( "." );
            }
            if( pos == 0 )
            {
                return path.substr( 0, 1 );
            }
            return path.substr( 0, pos );
        }

        void StartVfsBuild()
        {
            // Non-blocking: the worker builds while the UI runs. RebuildVfs()
            // waits for it before the game is allowed to proceed.
            ModContentRegistry::GetInstance().BeginRefresh( ModManager::GetInstance() );
        }

        void RebuildVfs()
        {
            ModContentRegistry& registry = ModContentRegistry::GetInstance();
            const RefreshResult result = registry.RefreshIfNeeded( ModManager::GetInstance() );
            const std::shared_ptr< const VfsSnapshot > snapshot = registry.GetSnapshot();
            Log::Info( "[MobileModLoader] VFS: %u files, %u conflicts (result=%d)",
                       snapshot ? static_cast< unsigned int >( snapshot->GetFileCount() ) : 0u,
                       snapshot ? static_cast< unsigned int >( snapshot->GetConflictCount() ) : 0u,
                       static_cast< int >( result ) );
            const std::string error = registry.GetLastBuildError();
            if( !error.empty() )
            {
                Log::Error( "[MobileModLoader] VFS not updated: %s", error.c_str() );
            }
        }

        bool SplitCommandLine( const std::string& text,
                               std::vector< std::string >& tokens )
        {
            tokens.clear();
            std::size_t position = 0;
            while( position < text.size() )
            {
                while( position < text.size() &&
                       ( text[ position ] == ' ' || text[ position ] == '\t' ) )
                {
                    ++position;
                }
                const std::size_t start = position;
                while( position < text.size() &&
                       text[ position ] != ' ' && text[ position ] != '\t' )
                {
                    ++position;
                }
                if( position > start )
                {
                    tokens.push_back( text.substr( start, position - start ) );
                }
            }
            return !tokens.empty();
        }

        void AppendUtf8( std::string& out, unsigned int codepoint )
        {
            if( codepoint <= 0x7F )
            {
                out += static_cast< char >( codepoint );
            }
            else if( codepoint <= 0x7FF )
            {
                out += static_cast< char >( 0xC0 | ( codepoint >> 6 ) );
                out += static_cast< char >( 0x80 | ( codepoint & 0x3F ) );
            }
            else if( codepoint <= 0xFFFF )
            {
                out += static_cast< char >( 0xE0 | ( codepoint >> 12 ) );
                out += static_cast< char >( 0x80 | ( ( codepoint >> 6 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( codepoint & 0x3F ) );
            }
            else
            {
                out += static_cast< char >( 0xF0 | ( codepoint >> 18 ) );
                out += static_cast< char >( 0x80 | ( ( codepoint >> 12 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( ( codepoint >> 6 ) & 0x3F ) );
                out += static_cast< char >( 0x80 | ( codepoint & 0x3F ) );
            }
        }

        // CustomText INIs are UTF-16 with a BOM in the original mods. Convert
        // them to UTF-8 so the regular INI reader can parse them.
        std::string CustomTextToUtf8( const std::string& raw )
        {
            if( raw.size() >= 2 )
            {
                const unsigned char first = static_cast< unsigned char >( raw[ 0 ] );
                const unsigned char second = static_cast< unsigned char >( raw[ 1 ] );
                if( ( first == 0xFF && second == 0xFE ) ||
                    ( first == 0xFE && second == 0xFF ) )
                {
                    const bool littleEndian = first == 0xFF;
                    std::string out;
                    out.reserve( raw.size() / 2 );
                    unsigned int highSurrogate = 0;
                    for( std::size_t i = 2; i + 1 < raw.size(); i += 2 )
                    {
                        const unsigned int a = static_cast< unsigned char >( raw[ i ] );
                        const unsigned int b = static_cast< unsigned char >( raw[ i + 1 ] );
                        const unsigned int unit = littleEndian ? ( a | ( b << 8 ) )
                                                               : ( ( a << 8 ) | b );
                        if( unit >= 0xD800 && unit <= 0xDBFF )
                        {
                            highSurrogate = unit;
                            continue;
                        }
                        unsigned int codepoint = unit;
                        if( unit >= 0xDC00 && unit <= 0xDFFF && highSurrogate != 0 )
                        {
                            codepoint = 0x10000 +
                                        ( ( highSurrogate - 0xD800 ) << 10 ) +
                                        ( unit - 0xDC00 );
                        }
                        highSurrogate = 0;
                        AppendUtf8( out, codepoint );
                    }
                    return out;
                }
            }
            return raw; // no BOM: assume UTF-8
        }

        std::string UnescapeIniValue( const std::string& value )
        {
            std::string out;
            out.reserve( value.size() );
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                if( value[ i ] == '\\' && i + 1 < value.size() &&
                    ( value[ i + 1 ] == '"' || value[ i + 1 ] == '\\' ) )
                {
                    out += value[ ++i ];
                }
                else
                {
                    out += value[ i ];
                }
            }
            return out;
        }

        // Parsed CustomText/<language>.ini merged across mods. Invalidated
        // when the published snapshot or the language changes.
        struct CustomTextCache
        {
            CustomTextCache()
                : valid( false )
            {
            }

            std::weak_ptr< const VfsSnapshot > snapshot;
            std::string language;
            // section (lowercase) + '\x1f' + key (lowercase)
            std::map< std::string, std::string > values;
            bool valid;
        };

        CustomTextCache sCustomTextCache;
        std::mutex sCustomTextMutex;
    }

    bool Initialize( SDL_Window* window )
    {
        if( sInitialized )
        {
            Log::Info( "[MobileModLoader] Initialize() called twice; already initialized" );
            return true;
        }

        sInitialized = true;

        bool vfsBuildStarted = false;

        // The Android activity publishes the active storage root (legacy or
        // shared). Mods live next to the game assets, in <root>/Mods.
        const char* gameRoot = std::getenv( "SHAR_GAME_ROOT" );
        if( gameRoot != NULL && gameRoot[ 0 ] != '\0' )
        {
            std::string modsDirectory = PathUtils::Join( gameRoot, "Mods" );
            if( !ModScanner::DirectoryExists( modsDirectory ) )
            {
                const std::string lowerCase = PathUtils::Join( gameRoot, "mods" );
                if( ModScanner::DirectoryExists( lowerCase ) )
                {
                    modsDirectory = lowerCase;
                }
            }
            ModManager::GetInstance().SetModsDirectory( modsDirectory );

            // Resolve the settings file with a real writability check instead
            // of assuming a path: Mods/ first, then the game root, then the
            // app's internal storage on Android.
            std::vector< std::string > candidates;
            candidates.push_back( PathUtils::Join( modsDirectory, "ModLoader.ini" ) );
            candidates.push_back( PathUtils::Join( gameRoot, "ModLoader.ini" ) );
#if defined( MML_HAS_SDL_UI )
            const char* internal = SDL_AndroidGetInternalStoragePath();
            if( internal != NULL && internal[ 0 ] != '\0' )
            {
                candidates.push_back( PathUtils::Join( internal, "ModLoader.ini" ) );
            }
#endif
            const std::string settingsPath = ModSettings::ChoosePath( candidates );
            if( !settingsPath.empty() )
            {
                if( ModManager::GetInstance().LoadModSettings( settingsPath ) )
                {
                    Log::Info( "[MobileModLoader] Settings file: '%s'", settingsPath.c_str() );
                }
                else
                {
                    Log::Error( "[MobileModLoader] Could not read settings file: '%s'",
                                settingsPath.c_str() );
                }

                // Per-mod values live next to ModLoader.ini, in their own
                // file, and never in the game's save directories.
                const std::string configPath =
                    PathUtils::Join( ParentDirectory( settingsPath ), "ModSettings.ini" );
                ModConfiguration& configuration = ModConfiguration::GetInstance();
                if( configuration.Load( configPath ) )
                {
                    Log::Info( "[MobileModLoader] Per-mod settings file: '%s'",
                               configPath.c_str() );
                }
                else
                {
                    Log::Error( "[MobileModLoader] Could not read per-mod settings: '%s'",
                                configPath.c_str() );
                }
            }
            else
            {
                Log::Error( "[MobileModLoader] No writable location for ModLoader.ini" );
            }

            ModManager::GetInstance().RefreshAutomatic();
            StartVfsBuild();
            vfsBuildStarted = true;
            InstallRadSource();
        }
        else
        {
            Log::Info( "[MobileModLoader] Mods directory not configured (SHAR_GAME_ROOT unset)" );
        }

#if defined( MML_HAS_SDL_UI )
        if( window != NULL )
        {
            Ui::Run( ModManager::GetInstance(), window );
        }
        else
        {
            Log::Info( "[MobileModLoader] UI skipped (no SDL window)" );
        }
#else
        (void)window;
#endif

        // The game may only proceed once the snapshot matches the final
        // selection. This waits for the background build if it is still
        // running; there is no UI left to freeze at this point.
        if( vfsBuildStarted )
        {
            RebuildVfs();
        }

        Log::Info( "[MobileModLoader] Initialized" );
        return true;
    }

    bool GetHackFileText( const std::string& fileName,
                          std::string& contents )
    {
        contents.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }

        const std::string wantedFile = PathUtils::ToLowerAscii( fileName );
        const std::vector< ModContent >& contentsList = snapshot->GetContents();
        // Highest load priority first: the last mounted mod wins.
        for( std::size_t i = contentsList.size(); i > 0; --i )
        {
            const std::vector< ModHackFile >& hacks =
                contentsList[ i - 1 ].hackFiles;
            for( std::size_t j = 0; j < hacks.size(); ++j )
            {
                if( PathUtils::ToLowerAscii( hacks[ j ].name ) == wantedFile )
                {
                    contents = hacks[ j ].text;
                    return true;
                }
            }
        }
        return false;
    }

    bool GetHackFileSources( const std::string& fileName,
                             std::vector< ModHackFileSource >& sources )
    {
        sources.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }

        const std::string wantedFile = PathUtils::ToLowerAscii( fileName );
        const std::vector< ModContent >& contentsList = snapshot->GetContents();
        bool foundAny = false;
        // Highest load priority first: the last mounted mod wins first.
        for( std::size_t i = contentsList.size(); i > 0; --i )
        {
            const ModContent& content = contentsList[ i - 1 ];
            const std::vector< ModHackFile >& hacks = content.hackFiles;
            for( std::size_t j = 0; j < hacks.size(); ++j )
            {
                if( PathUtils::ToLowerAscii( hacks[ j ].name ) != wantedFile )
                {
                    continue;
                }
                ModHackFileSource source;
                source.modFileName = content.modFileName;
                source.archiveEntryPath = hacks[ j ].name;
                source.text = hacks[ j ].text;
                sources.push_back( source );
                foundAny = true;
            }
        }
        return foundAny;
    }

    void SetModFileTransformHook( ModFileTransformHook hook )
    {
        std::lock_guard< std::mutex > lock( sFileTransformMutex );
        sFileTransformHook = hook;
    }

    bool ApplyModFileTransformHook( const std::string& gamePath,
                                    const std::string& requestedFormat,
                                    const std::vector< unsigned char >& input,
                                    std::string& output )
    {
        ModFileTransformHook hook = NULL;
        {
            std::lock_guard< std::mutex > lock( sFileTransformMutex );
            hook = sFileTransformHook;
        }
        if( hook == NULL )
        {
            return false;
        }
        output.clear();
        return hook( gamePath, requestedFormat, input, output );
    }

    bool ReadModFileBytes( const std::string& gamePath,
                           std::vector< unsigned char >& bytes,
                           std::size_t maximumSize )
    {
        bytes.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }
        std::string value = gamePath;
        for( std::size_t i = 0; i < value.size(); ++i )
        {
            if( value[ i ] == '\\' )
            {
                value[ i ] = '/';
            }
        }
        if( !value.empty() && value[ 0 ] == '/' )
        {
            value.erase( 0, 1 );
        }
        if( PathUtils::StartsWithCaseInsensitive( value, "gamedata/" ) )
        {
            value.erase( 0, 9 );
        }
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( value, normalized ) )
        {
            return false;
        }
        VfsFile file;
        if( !snapshot->Resolve( normalized, file ) )
        {
            return false;
        }
        if( file.size > maximumSize ||
            file.size > std::numeric_limits< std::size_t >::max() )
        {
            return false;
        }
        VfsFileHandle handle;
        std::string error;
        if( !VfsSnapshot::Open( snapshot, normalized, handle, error ) )
        {
            return false;
        }
        if( !handle.Read( bytes, error ) )
        {
            bytes.clear();
            return false;
        }
        return true;
    }

    bool GetHackEntries( const std::string& iniFile,
                         std::vector< ModHackEntry >& entries )
    {
        entries.clear();
        std::string text;
        if( !GetHackFileText( iniFile, text ) )
        {
            return false;
        }
        IniFile ini;
        ini.Parse( text );
        const std::vector< IniFile::Entry >& parsed = ini.GetEntries();
        entries.reserve( parsed.size() );
        for( std::size_t i = 0; i < parsed.size(); ++i )
        {
            ModHackEntry entry;
            entry.section = parsed[ i ].section;
            entry.key = parsed[ i ].key;
            entry.value = parsed[ i ].value;
            entry.sectionIndex = parsed[ i ].sectionIndex;
            entries.push_back( entry );
        }
        return true;
    }

    bool GetMergedHackEntries( const std::string& iniFile,
                               std::vector< ModHackEntry >& entries )
    {
        entries.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }

        const std::string wantedFile = PathUtils::ToLowerAscii( iniFile );
        const std::vector< ModContent >& contentsList = snapshot->GetContents();
        std::map< std::string, std::size_t > indexByKey;
        bool foundAny = false;

        // Lowest load priority first so a higher-priority mod's duplicate
        // (section, key) replaces the value while untouched keys survive.
        for( std::size_t i = 0; i < contentsList.size(); ++i )
        {
            const std::vector< ModHackFile >& hacks =
                contentsList[ i ].hackFiles;
            for( std::size_t j = 0; j < hacks.size(); ++j )
            {
                if( PathUtils::ToLowerAscii( hacks[ j ].name ) != wantedFile )
                {
                    continue;
                }
                foundAny = true;
                IniFile ini;
                ini.Parse( hacks[ j ].text );
                const std::vector< IniFile::Entry >& parsed = ini.GetEntries();
                for( std::size_t k = 0; k < parsed.size(); ++k )
                {
                    ModHackEntry entry;
                    entry.section = parsed[ k ].section;
                    entry.key = parsed[ k ].key;
                    entry.value = parsed[ k ].value;
                    entry.sectionIndex = parsed[ k ].sectionIndex;
                    const std::string mapKey =
                        PathUtils::ToLowerAscii( entry.section ) + '\x1f' +
                        PathUtils::ToLowerAscii( entry.key );
                    const std::map< std::string, std::size_t >::iterator found =
                        indexByKey.find( mapKey );
                    if( found != indexByKey.end() )
                    {
                        entries[ found->second ] = entry;
                    }
                    else
                    {
                        indexByKey[ mapKey ] = entries.size();
                        entries.push_back( entry );
                    }
                }
            }
        }
        return foundAny;
    }

    bool GetHackSettingBool( const std::string& iniFile,
                             const std::string& section,
                             const std::string& key,
                             bool& value )
    {
        std::string text;
        if( !GetHackSetting( iniFile, section, key, text ) )
        {
            return false;
        }
        const std::string lower = PathUtils::ToLowerAscii( text );
        if( lower == "1" || lower == "true" || lower == "yes" || lower == "on" )
        {
            value = true;
            return true;
        }
        if( lower == "0" || lower == "false" || lower == "no" || lower == "off" )
        {
            value = false;
            return true;
        }
        return false;
    }

    bool GetHackSetting( const std::string& iniFile,
                         const std::string& section,
                         const std::string& key,
                         std::string& value )
    {
        value.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }

        const std::string wantedFile = PathUtils::ToLowerAscii( iniFile );
        const std::string wantedSection = PathUtils::ToLowerAscii( section );
        const std::string wantedKey = PathUtils::ToLowerAscii( key );
        const std::vector< ModContent >& contents = snapshot->GetContents();
        // Highest load priority first: the last mounted mod wins.
        for( std::size_t i = contents.size(); i > 0; --i )
        {
            const std::vector< ModHackFile >& hacks = contents[ i - 1 ].hackFiles;
            for( std::size_t j = 0; j < hacks.size(); ++j )
            {
                if( PathUtils::ToLowerAscii( hacks[ j ].name ) != wantedFile )
                {
                    continue;
                }
                IniFile ini;
                ini.Parse( hacks[ j ].text );
                const std::vector< IniFile::Entry >& entries = ini.GetEntries();
                for( std::size_t k = 0; k < entries.size(); ++k )
                {
                    if( PathUtils::ToLowerAscii( entries[ k ].section ) == wantedSection &&
                        PathUtils::ToLowerAscii( entries[ k ].key ) == wantedKey )
                    {
                        value = entries[ k ].value;
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool GetCustomTextOverride( const std::string& language,
                                const std::string& key,
                                std::string& value )
    {
        value.clear();
        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( !snapshot )
        {
            return false;
        }

        std::lock_guard< std::mutex > lock( sCustomTextMutex );
        const std::shared_ptr< const VfsSnapshot > cached = sCustomTextCache.snapshot.lock();
        // Compare control blocks, not raw pointers: a new snapshot may reuse
        // the address of an already released one.
        const bool sameSnapshot =
            cached && !cached.owner_before( snapshot ) && !snapshot.owner_before( cached );
        if( !sCustomTextCache.valid || !sameSnapshot ||
            PathUtils::ToLowerAscii( sCustomTextCache.language ) !=
                PathUtils::ToLowerAscii( language ) )
        {
            sCustomTextCache.snapshot = snapshot;
            sCustomTextCache.language = language;
            sCustomTextCache.values.clear();
            sCustomTextCache.valid = true;

            const std::string languageFile = PathUtils::ToLowerAscii(
                "CustomText/" + language + ".ini" );
            const std::string genericFolderFile =
                PathUtils::ToLowerAscii( "CustomText/CustomText.ini" );
            const std::string rootFile =
                PathUtils::ToLowerAscii( "CustomText.ini" );
            const std::vector< ModContent >& contents = snapshot->GetContents();
            // Highest load priority first: the last mounted mod wins. Inside
            // one mod a language-specific file overrides the generic and root
            // CustomText.ini files; keys from earlier candidates fill gaps.
            for( std::size_t i = contents.size(); i > 0; --i )
            {
                const std::vector< ModHackFile >& texts =
                    contents[ i - 1 ].customTextFiles;
                const std::string wanted[ 3 ] = {
                    languageFile, genericFolderFile, rootFile
                };
                for( std::size_t w = 0; w < 3; ++w )
                {
                    for( std::size_t j = 0; j < texts.size(); ++j )
                    {
                        if( PathUtils::ToLowerAscii( texts[ j ].name ) != wanted[ w ] )
                        {
                            continue;
                        }
                        IniFile ini;
                        ini.Parse( CustomTextToUtf8( texts[ j ].text ) );
                        const std::vector< IniFile::Entry >& entries = ini.GetEntries();
                        for( std::size_t k = 0; k < entries.size(); ++k )
                        {
                            const std::string entrySection =
                                PathUtils::ToLowerAscii( entries[ k ].section );
                            const std::string entryKey =
                                PathUtils::ToLowerAscii( entries[ k ].key );
                            const std::string mapKey =
                                entrySection + '\x1f' + entryKey;
                            if( sCustomTextCache.values.find( mapKey ) ==
                                sCustomTextCache.values.end() )
                            {
                                sCustomTextCache.values[ mapKey ] =
                                    UnescapeIniValue( entries[ k ].value );
                            }
                        }
                    }
                }
            }
        }

        const std::map< std::string, std::string >::const_iterator it =
            sCustomTextCache.values.find(
                std::string( "customtext" ) + '\x1f' +
                PathUtils::ToLowerAscii( key ) );
        if( it == sCustomTextCache.values.end() )
        {
            return false;
        }
        value = it->second;
        return true;
    }

    bool GetCustomTextOverrideForScope( const std::string& language,
                                        int levelNumber, int missionNumber,
                                        const std::string& key,
                                        std::string& value )
    {
        // Make sure the cache is populated for this language by querying the
        // global helper first (it shares the same cache and mutex).
        std::string unused;
        GetCustomTextOverride( language, key, unused );

        std::vector< std::string > sections;
        if( levelNumber > 0 && missionNumber > 0 )
        {
            char section[ 64 ];
            std::snprintf( section, sizeof( section ), "customtextl%dm%d",
                           levelNumber, missionNumber );
            sections.push_back( section );
        }
        if( levelNumber > 0 )
        {
            char section[ 64 ];
            std::snprintf( section, sizeof( section ), "customtextl%d",
                           levelNumber );
            sections.push_back( section );
        }
        sections.push_back( "customtext" );

        std::lock_guard< std::mutex > lock( sCustomTextMutex );
        const std::string keyLower = PathUtils::ToLowerAscii( key );
        for( std::size_t i = 0; i < sections.size(); ++i )
        {
            const std::string mapKey = sections[ i ] + '\x1f' + keyLower;
            const std::map< std::string, std::string >::const_iterator it =
                sCustomTextCache.values.find( mapKey );
            if( it != sCustomTextCache.values.end() )
            {
                value = it->second;
                return true;
            }
        }
        value.clear();
        return false;
    }

    bool GetHackSettingFloat( const std::string& iniFile,
                              const std::string& section,
                              const std::string& key,
                              float minimum, float maximum,
                              float& value )
    {
        std::string text;
        if( !GetHackSetting( iniFile, section, key, text ) )
        {
            return false;
        }
        return HackSettings::ParseFloat( text, minimum, maximum, value );
    }

    bool GetHackLevelSetting( const std::string& iniFile,
                              const std::string& section,
                              int levelIndex, int keyOffset,
                              float minimum, float maximum,
                              float& value )
    {
        if( levelIndex < 0 )
        {
            return false;
        }
        return GetHackSettingFloat( iniFile, section,
                                    HackSettings::LevelKey( levelIndex, keyOffset ),
                                    minimum, maximum, value );
    }

    bool IsBuiltinHackEnabled( const std::string& id, bool defaultValue )
    {
        return ModManager::GetInstance().IsBuiltinHackEnabled( id, defaultValue );
    }

    bool GetBuiltinHackOption( const std::string& id, const std::string& key,
                               std::string& value )
    {
        return ModManager::GetInstance().GetBuiltinHackOption( id, key, value );
    }

    bool LoadHackSettingsEarly()
    {
        const char* gameRoot = std::getenv( "SHAR_GAME_ROOT" );
        if( gameRoot == NULL || gameRoot[ 0 ] == '\0' )
        {
            return false;
        }
        const std::string root( gameRoot );
        std::string modsDirectory = PathUtils::Join( root, "Mods" );
        if( !ModScanner::DirectoryExists( modsDirectory ) )
        {
            const std::string lower = PathUtils::Join( root, "mods" );
            if( ModScanner::DirectoryExists( lower ) )
            {
                modsDirectory = lower;
            }
        }
        std::vector< std::string > candidates;
        candidates.push_back( PathUtils::Join( modsDirectory, "ModLoader.ini" ) );
        candidates.push_back( PathUtils::Join( root, "ModLoader.ini" ) );
#if defined( MML_HAS_SDL_UI )
        const char* internal = SDL_AndroidGetInternalStoragePath();
        if( internal != NULL && internal[ 0 ] != '\0' )
        {
            candidates.push_back( PathUtils::Join( internal, "ModLoader.ini" ) );
        }
#endif
        const std::string path = ModSettings::ChoosePath( candidates );
        if( path.empty() )
        {
            return false;
        }
        return ModManager::GetInstance().LoadModSettings( path );
    }

    bool IsHackRequestedByEnabledMod( const std::string& hack )
    {
        const std::string wanted = CanonicalHackId( hack );
        const std::vector< ModInfo >& mods = ModManager::GetInstance().GetMods();
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            if( !mods[ i ].enabled || !mods[ i ].valid )
            {
                continue;
            }
            const std::vector< std::string >& required =
                mods[ i ].capabilities.requiredHacks;
            for( std::size_t j = 0; j < required.size(); ++j )
            {
                if( CanonicalHackId( required[ j ] ) == wanted )
                {
                    return true;
                }
            }
            const std::vector< std::string >& optional =
                mods[ i ].capabilities.optionalHacks;
            for( std::size_t j = 0; j < optional.size(); ++j )
            {
                if( CanonicalHackId( optional[ j ] ) == wanted )
                {
                    return true;
                }
            }
        }
        return false;
    }

    bool IsHackRequiredByEnabledMod( const std::string& hack )
    {
        const std::string wanted = CanonicalHackId( hack );
        if( wanted.empty() )
        {
            return false;
        }
        const HackRegistry& registry = HackRegistry::GetInstance();
        const std::vector< ModInfo >& mods = ModManager::GetInstance().GetMods();
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            if( !mods[ i ].enabled || !mods[ i ].valid )
            {
                continue;
            }
            const HackResolution resolution =
                registry.Resolve( mods[ i ].capabilities.requiredHacks );
            if( resolution.Find( wanted ) != NULL )
            {
                return true;
            }
            const HackResolution optionalResolution =
                registry.Resolve( mods[ i ].capabilities.optionalHacks );
            if( optionalResolution.Find( wanted ) != NULL )
            {
                return true;
            }
        }
        return false;
    }

    unsigned long long GetModContentRevision()
    {
        return ModContentRegistry::GetInstance().GetContentRevision();
    }

    void RegisterSoundResourcePath( unsigned int key,
                                    const std::string& path )
    {
        if( key == 0 || path.empty() )
        {
            return;
        }
        std::lock_guard< std::mutex > lock( sSoundPathMutex );
        sSoundResourcePaths[ key ] = path;
    }

    bool ResolveRadSoundPath( const std::string& radPath, std::string& path )
    {
        path.clear();
        if( radPath.size() < 3 || radPath[ 0 ] != '0' ||
            ( radPath[ 1 ] != 'x' && radPath[ 1 ] != 'X' ) )
        {
            return false;
        }
        unsigned long long value = 0;
        for( std::size_t i = 2; i < radPath.size(); ++i )
        {
            const char c = radPath[ i ];
            unsigned int digit = 0;
            if( c >= '0' && c <= '9' )
            {
                digit = static_cast< unsigned int >( c - '0' );
            }
            else if( c >= 'a' && c <= 'f' )
            {
                digit = static_cast< unsigned int >( c - 'a' + 10 );
            }
            else if( c >= 'A' && c <= 'F' )
            {
                digit = static_cast< unsigned int >( c - 'A' + 10 );
            }
            else
            {
                return false;
            }
            value = value * 16ULL + digit;
            if( value > 0xFFFFFFFFULL )
            {
                return false;
            }
        }
        if( value == 0 )
        {
            return false;
        }
        std::lock_guard< std::mutex > lock( sSoundPathMutex );
        const std::map< unsigned int, std::string >::const_iterator it =
            sSoundResourcePaths.find( static_cast< unsigned int >( value ) );
        if( it == sSoundResourcePaths.end() )
        {
            return false;
        }
        path = it->second;
        return true;
    }

    bool GameFileExists( const std::string& gamePath )
    {
        std::string value = gamePath;
        for( std::size_t i = 0; i < value.size(); ++i )
        {
            if( value[ i ] == '\\' )
            {
                value[ i ] = '/';
            }
        }
        if( !value.empty() && value[ 0 ] == '/' )
        {
            value.erase( 0, 1 );
        }
        if( PathUtils::StartsWithCaseInsensitive( value, "gamedata/" ) )
        {
            value.erase( 0, 9 );
        }
        std::string normalized;
        if( !PathUtils::NormalizeVirtualPath( value, normalized ) )
        {
            return false;
        }

        const std::shared_ptr< const VfsSnapshot > snapshot =
            ModContentRegistry::GetInstance().GetSnapshot();
        if( snapshot )
        {
            VfsFile file;
            if( snapshot->Resolve( normalized, file ) )
            {
                return true;
            }
        }

        const std::shared_ptr< BaseGameFileSystem > baseFiles =
            GetCachedDefaultBaseGameFileSystem();
        if( !baseFiles )
        {
            return false;
        }
        bool isDirectory = false;
        return baseFiles->Exists( normalized, isDirectory ) && !isDirectory;
    }

    void SetGameLanguage( const std::string& code )
    {
        // Only the codes the engine and FCM use are accepted. An unknown
        // language keeps the previous value instead of inventing one.
        if( code != "E" && code != "F" && code != "G" && code != "S" )
        {
            return;
        }
        std::lock_guard< std::mutex > lock( sLanguageMutex );
        sGameLanguage = code;
    }

    std::string GetGameLanguage()
    {
        std::lock_guard< std::mutex > lock( sLanguageMutex );
        return sGameLanguage;
    }

    LuaGameHooks::LuaGameHooks()
    {
        std::memset( this, 0, sizeof( *this ) );
    }

    void SetLuaGameHooks( const LuaGameHooks* hooks )
    {
        if( hooks != NULL )
        {
            sLuaGameHooks = *hooks;
        }
        else
        {
            sLuaGameHooks = LuaGameHooks();
        }
    }

    const LuaGameHooks* GetLuaGameHooks()
    {
        return &sLuaGameHooks;
    }

    std::string GetModCommandLine()
    {
        ModManager& mods = ModManager::GetInstance();
        const std::vector< std::string > order = mods.GetEffectiveLoadOrder();
        const std::vector< ModInfo >& installed = mods.GetMods();

        std::string result;
        std::vector< std::string > applied; // lowercase tokens, no duplicates
        std::vector< std::string > tokens;
        for( std::size_t i = 0; i < order.size(); ++i )
        {
            const ModInfo* info = NULL;
            for( std::size_t j = 0; j < installed.size(); ++j )
            {
                if( PathUtils::ToLowerAscii( installed[ j ].fileName ) ==
                    PathUtils::ToLowerAscii( order[ i ] ) )
                {
                    info = &installed[ j ];
                    break;
                }
            }
            if( info == NULL || !info->enabled ||
                !SplitCommandLine( info->metadata.commandLine, tokens ) )
            {
                continue;
            }
            for( std::size_t t = 0; t < tokens.size(); ++t )
            {
                std::string token = tokens[ t ];
                while( !token.empty() && ( token[ 0 ] == '-' || token[ 0 ] == '/' ) )
                {
                    token.erase( 0, 1 );
                }
                if( token.empty() )
                {
                    continue;
                }
                const std::string normalized = PathUtils::ToLowerAscii( token );
                bool seen = false;
                for( std::size_t s = 0; s < applied.size(); ++s )
                {
                    if( applied[ s ] == normalized )
                    {
                        seen = true;
                        break;
                    }
                }
                if( seen )
                {
                    continue;
                }
                applied.push_back( normalized );
                if( !result.empty() )
                {
                    result += ' ';
                }
                result += token;
            }
        }
        return result;
    }

    void Shutdown()
    {
        if( !sInitialized )
        {
            return;
        }

        ModConfiguration& configuration = ModConfiguration::GetInstance();
        if( configuration.IsDirty() )
        {
            if( configuration.Save() )
            {
                Log::Info( "[MobileModLoader] Per-mod settings saved" );
            }
            else
            {
                Log::Error( "[MobileModLoader] Could not save per-mod settings" );
            }
        }

        sInitialized = false;
        Log::Info( "[MobileModLoader] Shutdown" );
    }

    const char* GetVersion()
    {
        return "0.4.0";
    }
}
