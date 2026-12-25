#include "MetaIni.h"
#include "IniFile.h"
#include "../util/PathUtils.h"

#include <cmath>
#include <cstdlib>

namespace MobileModLoader
{
    namespace
    {
        struct DeclarationKey
        {
            const char* key;
            ModDeclarationKind kind;
        };

        const DeclarationKey kDeclarationKeys[] =
        {
            { "requiredhack", ModDeclarationKind::RequiredHack },
            { "optionalhack", ModDeclarationKind::OptionalHack },
            { "requiredmod", ModDeclarationKind::RequiredMod },
            { "conflictingmod", ModDeclarationKind::ConflictingMod },
            { "conflictinghack", ModDeclarationKind::ConflictingHack },
            { "supportedmod", ModDeclarationKind::SupportedMod },
            { "requiredframework", ModDeclarationKind::RequiredFramework },
            { "optionalframework", ModDeclarationKind::OptionalFramework },
            { "requiredlauncher", ModDeclarationKind::RequiredLauncher },
            { "unsupportedlauncher", ModDeclarationKind::UnsupportedLauncher },
            { "exclusive", ModDeclarationKind::Exclusive },
            { "forceoverride", ModDeclarationKind::ForceOverride },
            { "ignoreconflicts", ModDeclarationKind::IgnoreConflicts },
            { "main", ModDeclarationKind::Main },
            { "framework", ModDeclarationKind::Framework }
        };

        bool DeclarationKindFor( const std::string& key,
                                 ModDeclarationKind& kind )
        {
            const std::string lowered = PathUtils::ToLowerAscii( key );
            for( std::size_t i = 0;
                 i < sizeof( kDeclarationKeys ) / sizeof( kDeclarationKeys[ 0 ] );
                 ++i )
            {
                if( lowered == kDeclarationKeys[ i ].key )
                {
                    kind = kDeclarationKeys[ i ].kind;
                    return true;
                }
            }
            return false;
        }

        // Every known declaration key from any section, in file order. Unknown
        // keys and future extension keys are intentionally not recorded.
        void ExtractDeclarations( const IniFile& ini, ModMetadata& metadata )
        {
            const std::vector< IniFile::Entry >& entries = ini.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                ModDeclarationKind kind;
                if( !DeclarationKindFor( entries[ i ].key, kind ) )
                {
                    continue;
                }
                ModDeclaration declaration;
                declaration.kind = kind;
                declaration.value = entries[ i ].value;
                declaration.section = entries[ i ].section;
                declaration.sectionIndex = entries[ i ].sectionIndex;
                metadata.declarations.push_back( declaration );
            }
        }

        // Every [Setting] block of Meta.ini becomes a definition. Sections
        // repeat and are interleaved with [SettingCondition]/[SettingWarning]
        // blocks, so the block index recorded by the INI reader marks where
        // one definition ends and the next begins.
        std::string TrimSettingText( const std::string& text )
        {
            std::size_t begin = 0;
            while( begin < text.size() &&
                   ( text[ begin ] == ' ' || text[ begin ] == '\t' ||
                     text[ begin ] == '\r' || text[ begin ] == '\n' ) )
            {
                ++begin;
            }
            std::size_t end = text.size();
            while( end > begin &&
                   ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                     text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
            {
                --end;
            }
            return text.substr( begin, end - begin );
        }

        bool ParseSettingFloat( const std::string& text, float& value )
        {
            const std::string trimmed = TrimSettingText( text );
            if( trimmed.empty() )
            {
                return false;
            }
            char* end = NULL;
            const double parsed = std::strtod( trimmed.c_str(), &end );
            if( end == trimmed.c_str() || *end != '\0' ||
                !std::isfinite( parsed ) )
            {
                return false;
            }
            value = static_cast< float >( parsed );
            return true;
        }

        bool ParseSettingBool( const std::string& text, bool& value )
        {
            const std::string lowered =
                PathUtils::ToLowerAscii( TrimSettingText( text ) );
            if( lowered == "1" || lowered == "true" || lowered == "yes" ||
                lowered == "on" )
            {
                value = true;
                return true;
            }
            if( lowered == "0" || lowered == "false" || lowered == "no" ||
                lowered == "off" )
            {
                value = false;
                return true;
            }
            return false;
        }

        void ExtractSettingDefinitions( const IniFile& ini,
                                        ModMetadata& metadata )
        {
            ModSettingDefinition current;
            bool inSetting = false;
            unsigned int blockIndex = 0;
            const auto close = [ & ]()
            {
                if( inSetting && !current.name.empty() )
                {
                    metadata.settings.push_back( current );
                }
                inSetting = false;
            };

            const std::vector< IniFile::Entry >& entries = ini.GetEntries();
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const std::string section =
                    PathUtils::ToLowerAscii( entries[ i ].section );
                if( section != "setting" )
                {
                    close();
                    continue;
                }
                if( !inSetting || entries[ i ].sectionIndex != blockIndex )
                {
                    close();
                    current = ModSettingDefinition();
                    inSetting = true;
                    blockIndex = entries[ i ].sectionIndex;
                }
                const std::string key = PathUtils::ToLowerAscii( entries[ i ].key );
                if( key == "name" )
                {
                    current.name = entries[ i ].value;
                }
                else if( key == "type" )
                {
                    current.type = entries[ i ].value;
                }
                else if( key == "title" )
                {
                    current.title = entries[ i ].value;
                }
                else if( key == "default" )
                {
                    current.defaultValue = entries[ i ].value;
                }
                else if( key == "option" )
                {
                    current.options.push_back( entries[ i ].value );
                }
                else if( key == "min" )
                {
                    float value = 0.0f;
                    if( ParseSettingFloat( entries[ i ].value, value ) )
                    {
                        current.minimumValue = value;
                        current.hasMinimum = true;
                    }
                }
                else if( key == "max" )
                {
                    float value = 0.0f;
                    if( ParseSettingFloat( entries[ i ].value, value ) )
                    {
                        current.maximumValue = value;
                        current.hasMaximum = true;
                    }
                }
                else if( key == "integer" )
                {
                    bool value = false;
                    if( ParseSettingBool( entries[ i ].value, value ) )
                    {
                        current.integerOnly = value;
                    }
                }
            }
            close();
        }
    }

    bool ModDeclaration::IsMiscellaneousSection() const
    {
        return PathUtils::ToLowerAscii( section ) == "miscellaneous";
    }

    ModSettingDefinition::ModSettingDefinition()
        : minimumValue( 0.0f ),
          maximumValue( 0.0f ),
          hasMinimum( false ),
          hasMaximum( false ),
          integerOnly( false )
    {
    }

    bool ModSettingDefinition::IsEditable() const
    {
        const std::string lowered = PathUtils::ToLowerAscii( type );
        return lowered == "tickbox" || lowered == "multiplechoice" ||
               lowered == "number";
    }

    bool ModSettingDefinition::ResolveDefault( std::string& value ) const
    {
        const std::string lowered = PathUtils::ToLowerAscii( type );
        if( !defaultValue.empty() )
        {
            if( lowered == "tickbox" )
            {
                const std::string raw = PathUtils::ToLowerAscii( defaultValue );
                value = ( raw == "0" || raw == "false" ) ? "false" : "true";
            }
            else
            {
                value = defaultValue;
            }
            return true;
        }
        if( lowered == "tickbox" )
        {
            value = "false";
            return true;
        }
        if( lowered == "multiplechoice" )
        {
            value = "0";
            return true;
        }
        value.clear();
        return false;
    }

    void ExtractMetadata( const IniFile& ini,
                          const std::string& archiveStem,
                          ModMetadata& metadata )
    {
        metadata = ModMetadata();

        metadata.internalName = ini.GetValue( "Miscellaneous", "InternalName" );
        metadata.version = ini.GetValue( "Miscellaneous", "Version" );

        metadata.name = ini.GetValue( "Miscellaneous", "Name" );
        if( metadata.name.empty() )
        {
            metadata.name = ini.GetValue( "Miscellaneous", "Title" );
        }
        if( metadata.name.empty() )
        {
            metadata.name = ini.GetValue( "Description", "Title" );
        }
        if( metadata.name.empty() )
        {
            metadata.name = metadata.internalName;
        }
        if( metadata.name.empty() )
        {
            metadata.name = archiveStem;
        }

        const std::vector< std::string > authors = ini.GetValues( "Author", "Name" );
        for( std::size_t i = 0; i < authors.size(); ++i )
        {
            if( authors[ i ].empty() )
            {
                continue;
            }
            if( !metadata.author.empty() )
            {
                metadata.author += ", ";
            }
            metadata.author += authors[ i ];
        }

        metadata.description = ini.GetValue( "Miscellaneous", "Description" );
        if( metadata.description.empty() )
        {
            metadata.description = ini.GetValue( "Description", "Text" );
        }

        metadata.commandLine = ini.GetValue( "Miscellaneous", "CommandLine" );

        ExtractSettingDefinitions( ini, metadata );
        ExtractDeclarations( ini, metadata );
    }
}
