#include "ModConfiguration.h"

#include "../metadata/IniFile.h"
#include "../util/PathUtils.h"

#include <cstdio>
#include <fstream>
#include <sstream>

#if defined( _WIN32 )
#include <sys/stat.h>
#else
#include <sys/stat.h>
#endif

namespace MobileModLoader
{
    namespace
    {
        std::string Trim( const std::string& value )
        {
            std::size_t begin = 0;
            while( begin < value.size() &&
                   ( value[ begin ] == ' ' || value[ begin ] == '\t' ) )
            {
                ++begin;
            }
            std::size_t end = value.size();
            while( end > begin &&
                   ( value[ end - 1 ] == ' ' || value[ end - 1 ] == '\t' ) )
            {
                --end;
            }
            return value.substr( begin, end - begin );
        }
    }

    ModConfiguration::ModConfiguration()
        : m_Revision( 0 ),
          m_Dirty( false )
    {
    }

    ModConfiguration& ModConfiguration::GetInstance()
    {
        static ModConfiguration instance;
        return instance;
    }

    bool ModConfiguration::Load( const std::string& path )
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        m_Path = path;
        m_Values.clear();
        m_Dirty = false;

        if( path.empty() )
        {
            return false;
        }

        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        if( !input.is_open() )
        {
            // A missing file is normal: Save() creates it later. Only a file
            // that exists but cannot be read is an error.
#if defined( _WIN32 )
            struct _stat info;
            const bool exists = _stat( path.c_str(), &info ) == 0;
#else
            struct stat info;
            const bool exists = stat( path.c_str(), &info ) == 0;
#endif
            return !exists;
        }

        std::ostringstream buffer;
        buffer << input.rdbuf();
        IniFile ini;
        ini.Parse( buffer.str() );

        const std::vector< IniFile::Entry >& entries = ini.GetEntries();
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const std::string mod = PathUtils::ToLowerAscii( entries[ i ].section );
            const std::string key = Trim( entries[ i ].key );
            if( mod.empty() || key.empty() )
            {
                continue;
            }
            m_Values[ mod ][ key ] = entries[ i ].value;
        }
        ++m_Revision;
        return true;
    }

    bool ModConfiguration::Save()
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        if( m_Path.empty() )
        {
            return false;
        }

        // Temporary file + rename, so a crash mid-write cannot truncate the
        // previous settings file.
        const std::string temporary = m_Path + ".tmp";
        std::ofstream output( temporary.c_str(), std::ios::out | std::ios::trunc );
        if( !output.is_open() )
        {
            return false;
        }

        output << "; Mobile Mod Loader per-mod settings\n";
        for( std::map< std::string, ValueMap >::const_iterator mod = m_Values.begin();
             mod != m_Values.end(); ++mod )
        {
            output << "[" << mod->first << "]\n";
            for( ValueMap::const_iterator it = mod->second.begin();
                 it != mod->second.end(); ++it )
            {
                output << it->first << "=" << it->second << "\n";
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

    bool ModConfiguration::GetValue( const std::string& modFileName,
                                     const std::string& key,
                                     std::string& value ) const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        value.clear();
        const std::map< std::string, ValueMap >::const_iterator mod =
            m_Values.find( PathUtils::ToLowerAscii( modFileName ) );
        if( mod == m_Values.end() )
        {
            return false;
        }
        const std::string wanted = NormalizeKey( key );
        for( ValueMap::const_iterator it = mod->second.begin();
             it != mod->second.end(); ++it )
        {
            if( NormalizeKey( it->first ) == wanted )
            {
                value = it->second;
                return true;
            }
        }
        return false;
    }

    bool ModConfiguration::SetValue( const std::string& modFileName,
                                     const std::string& key,
                                     const std::string& value )
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        const std::string trimmed = Trim( key );
        if( modFileName.empty() || trimmed.empty() )
        {
            return false;
        }
        ValueMap& mod = m_Values[ PathUtils::ToLowerAscii( modFileName ) ];
        const std::string normalized = NormalizeKey( trimmed );
        for( ValueMap::iterator it = mod.begin(); it != mod.end(); ++it )
        {
            if( NormalizeKey( it->first ) != normalized )
            {
                continue;
            }
            if( it->second == value )
            {
                return false;
            }
            it->second = value;
            m_Dirty = true;
            ++m_Revision;
            return true;
        }
        mod[ trimmed ] = value;
        m_Dirty = true;
        ++m_Revision;
        return true;
    }

    bool ModConfiguration::RemoveValue( const std::string& modFileName,
                                        const std::string& key )
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        const std::map< std::string, ValueMap >::iterator mod =
            m_Values.find( PathUtils::ToLowerAscii( modFileName ) );
        if( mod == m_Values.end() )
        {
            return false;
        }
        const std::string normalized = NormalizeKey( key );
        for( ValueMap::iterator it = mod->second.begin();
             it != mod->second.end(); ++it )
        {
            if( NormalizeKey( it->first ) == normalized )
            {
                mod->second.erase( it );
                m_Dirty = true;
                ++m_Revision;
                return true;
            }
        }
        return false;
    }

    void ModConfiguration::GetValues(
        const std::string& modFileName,
        std::vector< std::pair< std::string, std::string > >& values ) const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        values.clear();
        const std::map< std::string, ValueMap >::const_iterator mod =
            m_Values.find( PathUtils::ToLowerAscii( modFileName ) );
        if( mod == m_Values.end() )
        {
            return;
        }
        for( ValueMap::const_iterator it = mod->second.begin();
             it != mod->second.end(); ++it )
        {
            values.push_back( *it );
        }
    }

    std::string ModConfiguration::GetPath() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Path;
    }

    bool ModConfiguration::HasStorage() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return !m_Path.empty();
    }

    bool ModConfiguration::IsDirty() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Dirty;
    }

    unsigned long long ModConfiguration::GetRevision() const
    {
        std::lock_guard< std::mutex > lock( m_Mutex );
        return m_Revision;
    }

    std::string ModConfiguration::NormalizeKey( const std::string& key )
    {
        return PathUtils::ToLowerAscii( Trim( key ) );
    }
}
