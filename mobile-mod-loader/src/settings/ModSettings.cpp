#include "ModSettings.h"

#include "../Localization.h"
#include "../metadata/IniFile.h"
#include "../util/PathUtils.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fstream>
#include <sstream>

#if defined( _WIN32 )
#include <io.h>
#include <sys/stat.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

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

        // Keeps the last occurrence of each entry, preserving its position.
        std::vector< std::string > DedupeLastWins( const std::vector< std::string >& input )
        {
            std::vector< std::string > result;
            for( std::size_t i = 0; i < input.size(); ++i )
            {
                const std::string key = ModSettings::NormalizeKey( input[ i ] );
                if( key.empty() )
                {
                    continue;
                }
                result.erase( std::remove( result.begin(), result.end(), key ), result.end() );
                result.push_back( key );
            }
            return result;
        }
    }

    ModSettings::ModSettings()
        : m_CompactSidebar( false ),
          m_ModDependencyButtonVisible( false ),
          m_UiLanguage( "es" ),
          m_Revision( 0 ),
          m_Dirty( false )
    {
    }

    bool ModSettings::Load( const std::string& path,
                            HackIdNormalizer normalizeHackId )
    {
        m_Path = path;
        m_Enabled.clear();
        m_LoadOrder.clear();
        m_HackEnabled.clear();
        m_HackOptions.clear();
        m_CompactSidebar = false;
        m_ModDependencyButtonVisible = false;
        m_UiLanguage = "es";
        m_Dirty = false;

        if( path.empty() )
        {
            return false;
        }

        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        if( !input.is_open() )
        {
            // A missing file is normal: Save() will create it later.
            return errno == ENOENT;
        }

        std::ostringstream buffer;
        buffer << input.rdbuf();
        const std::string text = buffer.str();

        IniFile ini;
        ini.Parse( text );
        std::vector< std::string > loadOrder;
        const std::vector< IniFile::Entry >& entries = ini.GetEntries();
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const std::string section = PathUtils::ToLowerAscii( entries[ i ].section );
            const std::string key = PathUtils::ToLowerAscii( entries[ i ].key );
            if( section == "mods" )
            {
                if( key == "enabled" )
                {
                    m_Enabled[ NormalizeKey( entries[ i ].value ) ] = true;
                }
                else if( key == "disabled" )
                {
                    m_Enabled[ NormalizeKey( entries[ i ].value ) ] = false;
                }
            }
            else if( section == "loadorder" && key == "mod" )
            {
                loadOrder.push_back( entries[ i ].value );
            }
            else if( section == "interface" && key == "compactsidebar" )
            {
                const std::string value =
                    PathUtils::ToLowerAscii( entries[ i ].value );
                m_CompactSidebar =
                    value == "1" || value == "true" || value == "yes";
            }
            else if( section == "interface" &&
                     key == "showmoddependencybutton" )
            {
                const std::string value =
                    PathUtils::ToLowerAscii( entries[ i ].value );
                m_ModDependencyButtonVisible =
                    value == "1" || value == "true" || value == "yes";
            }
            else if( section == "interface" && key == "language" )
            {
                Localization::Language language = Localization::Language::Spanish;
                if( Localization::ParseLanguage( entries[ i ].value, language ) )
                {
                    m_UiLanguage = Localization::LanguageCode( language );
                }
            }
            else if( section == "hacks" )
            {
                if( key == "enabled" || key == "disabled" )
                {
                    const std::string rawId =
                        PathUtils::ToLowerAscii( entries[ i ].value );
                    const std::string id = normalizeHackId != NULL
                        ? normalizeHackId( rawId )
                        : rawId;
                    m_HackEnabled[ id ] = key == "enabled";
                }
            }
            else if( section == "hackoptions" )
            {
                if( key.compare( 0, 7, "option." ) == 0 )
                {
                    const std::string rest = key.substr( 7 );
                    const std::size_t dot = rest.find( '.' );
                    if( dot != std::string::npos && dot > 0 &&
                        dot + 1 < rest.size() )
                    {
                        // Only the ID before the first dot is normalized;
                        // the option key and value keep their historical form.
                        const std::string rawId = rest.substr( 0, dot );
                        const std::string id = normalizeHackId != NULL
                            ? normalizeHackId( rawId )
                            : rawId;
                        m_HackOptions[ id + rest.substr( dot ) ] =
                            entries[ i ].value;
                    }
                }
            }
        }
        m_LoadOrder = DedupeLastWins( loadOrder );
        ++m_Revision;
        return true;
    }

    bool ModSettings::Save()
    {
        if( m_Path.empty() )
        {
            return false;
        }

        // Write to a temporary file and rename, so a crash mid-write cannot
        // leave a truncated ModLoader.ini.
        const std::string temporary = m_Path + ".tmp";
        std::ofstream output( temporary.c_str(), std::ios::out | std::ios::trunc );
        if( !output.is_open() )
        {
            return false;
        }

        output << "; Mobile Mod Loader settings\n[Mods]\n";
        for( std::map< std::string, bool >::const_iterator it = m_Enabled.begin();
             it != m_Enabled.end(); ++it )
        {
            output << ( it->second ? "Enabled=" : "Disabled=" ) << it->first << "\n";
        }
        if( !m_LoadOrder.empty() )
        {
            output << "[LoadOrder]\n";
            for( std::size_t i = 0; i < m_LoadOrder.size(); ++i )
            {
                output << "Mod=" << m_LoadOrder[ i ] << "\n";
            }
        }
        output << "[Interface]\n"
               << "CompactSidebar=" << ( m_CompactSidebar ? "1" : "0" ) << "\n"
               << "ShowModDependencyButton="
               << ( m_ModDependencyButtonVisible ? "1" : "0" ) << "\n"
               << "Language=" << m_UiLanguage << "\n";
        if( !m_HackEnabled.empty() )
        {
            output << "[Hacks]\n";
            for( std::map< std::string, bool >::const_iterator it = m_HackEnabled.begin();
                 it != m_HackEnabled.end(); ++it )
            {
                output << ( it->second ? "Enabled=" : "Disabled=" ) << it->first << "\n";
            }
        }
        if( !m_HackOptions.empty() )
        {
            output << "[HackOptions]\n";
            for( std::map< std::string, std::string >::const_iterator it = m_HackOptions.begin();
                 it != m_HackOptions.end(); ++it )
            {
                output << "Option." << it->first << "=" << it->second << "\n";
            }
        }
        output.close();
        if( !output )
        {
            std::remove( temporary.c_str() );
            return false;
        }

#if defined( _WIN32 )
        std::remove( m_Path.c_str() );
#endif
        if( std::rename( temporary.c_str(), m_Path.c_str() ) != 0 )
        {
            std::remove( temporary.c_str() );
            return false;
        }

        m_Dirty = false;
        return true;
    }

    bool ModSettings::IsEnabled( const std::string& key ) const
    {
        const std::map< std::string, bool >::const_iterator it =
            m_Enabled.find( NormalizeKey( key ) );
        return it != m_Enabled.end() ? it->second : false;
    }

    void ModSettings::SetEnabled( const std::string& key, bool enabled )
    {
        const std::string normalized = NormalizeKey( key );
        const std::map< std::string, bool >::const_iterator it = m_Enabled.find( normalized );
        if( it != m_Enabled.end() && it->second == enabled )
        {
            return;
        }
        m_Enabled[ normalized ] = enabled;
        m_Dirty = true;
        ++m_Revision;
    }

    const std::vector< std::string >& ModSettings::GetLoadOrder() const
    {
        return m_LoadOrder;
    }

    bool ModSettings::SetLoadOrder( const std::vector< std::string >& order )
    {
        const std::vector< std::string > normalized = DedupeLastWins( order );
        if( normalized == m_LoadOrder )
        {
            return false;
        }
        m_LoadOrder = normalized;
        m_Dirty = true;
        ++m_Revision;
        return true;
    }

    std::vector< std::string > ModSettings::GetEffectiveLoadOrder(
        const std::vector< std::string >& knownMods ) const
    {
        std::vector< std::string > known;
        for( std::size_t i = 0; i < knownMods.size(); ++i )
        {
            known.push_back( NormalizeKey( knownMods[ i ] ) );
        }
        std::sort( known.begin(), known.end() );
        known.erase( std::unique( known.begin(), known.end() ), known.end() );

        std::vector< std::string > effective;
        for( std::size_t i = 0; i < m_LoadOrder.size(); ++i )
        {
            if( std::find( known.begin(), known.end(), m_LoadOrder[ i ] ) != known.end() )
            {
                effective.push_back( m_LoadOrder[ i ] );
            }
        }
        for( std::size_t i = 0; i < known.size(); ++i )
        {
            if( std::find( effective.begin(), effective.end(), known[ i ] ) == effective.end() )
            {
                effective.push_back( known[ i ] );
            }
        }
        return effective;
    }

    unsigned long long ModSettings::GetRevision() const
    {
        return m_Revision;
    }

    bool ModSettings::IsCompactSidebar() const
    {
        return m_CompactSidebar;
    }

    void ModSettings::SetCompactSidebar( bool compact )
    {
        if( m_CompactSidebar == compact )
        {
            return;
        }
        m_CompactSidebar = compact;
        m_Dirty = true;
        ++m_Revision;
    }

    const std::string& ModSettings::GetUiLanguage() const
    {
        return m_UiLanguage;
    }

    bool ModSettings::SetUiLanguage( const std::string& code )
    {
        Localization::Language language = Localization::Language::Spanish;
        if( !Localization::ParseLanguage( code, language ) )
        {
            return false;
        }
        const std::string canonical = Localization::LanguageCode( language );
        if( m_UiLanguage == canonical )
        {
            return true;
        }
        m_UiLanguage = canonical;
        m_Dirty = true;
        ++m_Revision;
        return true;
    }

    bool ModSettings::IsModDependencyButtonVisible() const
    {
        return m_ModDependencyButtonVisible;
    }

    void ModSettings::SetModDependencyButtonVisible( bool visible )
    {
        if( m_ModDependencyButtonVisible == visible )
        {
            return;
        }
        m_ModDependencyButtonVisible = visible;
        m_Dirty = true;
        ++m_Revision;
    }

    bool ModSettings::IsHackEnabled( const std::string& id, bool defaultValue ) const
    {
        const std::string key = PathUtils::ToLowerAscii( id );
        const std::map< std::string, bool >::const_iterator it =
            m_HackEnabled.find( key );
        return it != m_HackEnabled.end() ? it->second : defaultValue;
    }

    bool ModSettings::HasHackEnabled( const std::string& id ) const
    {
        return m_HackEnabled.find( PathUtils::ToLowerAscii( id ) ) !=
               m_HackEnabled.end();
    }

    void ModSettings::SetHackEnabled( const std::string& id, bool enabled )
    {
        const std::string key = PathUtils::ToLowerAscii( id );
        if( key.empty() )
        {
            return;
        }
        const std::map< std::string, bool >::const_iterator it =
            m_HackEnabled.find( key );
        if( it != m_HackEnabled.end() && it->second == enabled )
        {
            return;
        }
        m_HackEnabled[ key ] = enabled;
        m_Dirty = true;
        ++m_Revision;
    }

    bool ModSettings::GetHackOption( const std::string& id, const std::string& key,
                                     std::string& value ) const
    {
        const std::string lookup = PathUtils::ToLowerAscii( id ) + "." +
                                   PathUtils::ToLowerAscii( key );
        const std::map< std::string, std::string >::const_iterator it =
            m_HackOptions.find( lookup );
        if( it == m_HackOptions.end() )
        {
            return false;
        }
        value = it->second;
        return true;
    }

    bool ModSettings::SetHackOption( const std::string& id, const std::string& key,
                                     const std::string& value )
    {
        const std::string lookup = PathUtils::ToLowerAscii( id ) + "." +
                                   PathUtils::ToLowerAscii( key );
        if( lookup.length() < 3 )
        {
            return false;
        }
        const std::map< std::string, std::string >::const_iterator it =
            m_HackOptions.find( lookup );
        if( it != m_HackOptions.end() && it->second == value )
        {
            return false;
        }
        m_HackOptions[ lookup ] = value;
        m_Dirty = true;
        ++m_Revision;
        return true;
    }

    const std::string& ModSettings::GetPath() const
    {
        return m_Path;
    }

    bool ModSettings::HasStorage() const
    {
        return !m_Path.empty();
    }

    bool ModSettings::IsDirty() const
    {
        return m_Dirty;
    }

    std::string ModSettings::NormalizeKey( const std::string& key )
    {
        return PathUtils::ToLowerAscii( PathUtils::NormalizeSeparators( key ) );
    }

    bool ModSettings::IsDirectoryWritable( const std::string& directory )
    {
        if( directory.empty() )
        {
            return false;
        }
        const std::string probe = PathUtils::Join( directory, ".mml-write-test" );
        std::ofstream output( probe.c_str(), std::ios::out | std::ios::trunc );
        if( !output.is_open() )
        {
            return false;
        }
        output << "x";
        output.close();
        const bool ok = !output.fail();
        std::remove( probe.c_str() );
        return ok;
    }

    bool ModSettings::IsPathWritable( const std::string& path )
    {
        if( path.empty() )
        {
            return false;
        }

#if defined( _WIN32 )
        struct _stat info;
        if( _stat( path.c_str(), &info ) == 0 )
        {
            return _access( path.c_str(), 2 ) == 0; // 2 = write
        }
#else
        struct stat info;
        if( stat( path.c_str(), &info ) == 0 )
        {
            return access( path.c_str(), W_OK ) == 0;
        }
#endif
        return IsDirectoryWritable( ParentDirectory( path ) );
    }

    std::string ModSettings::ChoosePath( const std::vector< std::string >& candidates )
    {
        for( std::size_t i = 0; i < candidates.size(); ++i )
        {
            if( IsPathWritable( candidates[ i ] ) )
            {
                return candidates[ i ];
            }
        }
        return std::string();
    }
}
