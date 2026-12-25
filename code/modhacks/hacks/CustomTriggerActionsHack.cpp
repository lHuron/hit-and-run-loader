#include <modhacks/hacks/CustomTriggerActionsHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::vector< CustomTriggerActionsHack::TriggerAction > sActions;

    struct Block
    {
        Block() : locatorType( -1 ), actionValue( 0 ) {}

        std::string type;
        std::string name;
        std::string trigger;
        std::string action;
        std::string condition;
        std::string value;
        int locatorType;
        int actionValue;
        std::vector< std::string > locatorNames;
    };

    struct ActionDef
    {
        std::string type;
        int value;
        ActionDef() : value( 0 ) {}
    };

    void CopyText( char* dst, std::size_t size, const std::string& src )
    {
        const std::size_t length = src.size() < size - 1 ? src.size() : size - 1;
        for( std::size_t i = 0; i < length; ++i )
        {
            dst[ i ] = src[ i ];
        }
        dst[ length ] = '\0';
    }

    bool ParseInt( const std::string& text, int& out )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < -100000 || parsed > 100000 )
        {
            return false;
        }
        out = static_cast< int >( parsed );
        return true;
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sActions.clear();

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomTriggerActions.ini",
                                              entries ) )
        {
            return;
        }
        std::map< std::string, ActionDef > actionDefs;
        std::map< std::string, std::string > conditionTypes;
        std::map< std::string, Block > triggerDefs;
        struct Link
        {
            std::string trigger, action, condition;
        };
        std::vector< Link > links;

        // Group entries by section instance: [Action], [Condition] and
        // [Trigger] are repeated, and [CustomTriggerAction] has no Name key.
        std::map< unsigned int, std::string > blockType;
        std::map< unsigned int,
                  std::map< std::string, std::vector< std::string > > > fields;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const std::string section = ModHack::ToLower( entries[ i ].section );
            blockType[ entries[ i ].sectionIndex ] = section;
            fields[ entries[ i ].sectionIndex ][ ModHack::ToLower( entries[ i ].key ) ]
                .push_back( entries[ i ].value );
        }

        typedef std::map< std::string, std::vector< std::string > > FieldMap;
        for( std::map< unsigned int, FieldMap >::const_iterator it =
                 fields.begin(); it != fields.end(); ++it )
        {
            const std::string& type = blockType[ it->first ];
            const FieldMap& f = it->second;

            if( type == "customtriggeraction" )
            {
                Link link;
                FieldMap::const_iterator tIt = f.find( "trigger" );
                FieldMap::const_iterator aIt = f.find( "action" );
                FieldMap::const_iterator cIt = f.find( "condition" );
                if( tIt != f.end() && !tIt->second.empty() )
                {
                    link.trigger = ModHack::ToLower( tIt->second[ 0 ] );
                }
                if( aIt != f.end() && !aIt->second.empty() )
                {
                    link.action = ModHack::ToLower( aIt->second[ 0 ] );
                }
                if( cIt != f.end() && !cIt->second.empty() )
                {
                    link.condition = ModHack::ToLower( cIt->second[ 0 ] );
                }
                if( !link.trigger.empty() && !link.action.empty() )
                {
                    links.push_back( link );
                }
                continue;
            }

            FieldMap::const_iterator nameIt = f.find( "name" );
            if( nameIt == f.end() || nameIt->second.empty() )
            {
                continue;
            }
            const std::string name = ModHack::ToLower( nameIt->second[ 0 ] );
            if( type == "action" )
            {
                ActionDef def;
                FieldMap::const_iterator typeIt = f.find( "type" );
                if( typeIt != f.end() && !typeIt->second.empty() )
                {
                    def.type = ModHack::ToLower( typeIt->second[ 0 ] );
                }
                FieldMap::const_iterator valueIt = f.find( "value" );
                if( valueIt != f.end() && !valueIt->second.empty() )
                {
                    ParseInt( valueIt->second[ 0 ], def.value );
                }
                actionDefs[ name ] = def;
            }
            else if( type == "condition" )
            {
                FieldMap::const_iterator typeIt = f.find( "type" );
                if( typeIt != f.end() && !typeIt->second.empty() )
                {
                    conditionTypes[ name ] = ModHack::ToLower( typeIt->second[ 0 ] );
                }
            }
            else if( type == "trigger" )
            {
                Block trigger;
                trigger.name = nameIt->second[ 0 ];
                FieldMap::const_iterator locTypeIt = f.find( "locatortype" );
                if( locTypeIt != f.end() && !locTypeIt->second.empty() )
                {
                    ParseInt( locTypeIt->second[ 0 ], trigger.locatorType );
                }
                FieldMap::const_iterator locIt = f.find( "locatorname" );
                if( locIt != f.end() )
                {
                    for( std::size_t j = 0;
                         j < locIt->second.size() &&
                         trigger.locatorNames.size() < 8; ++j )
                    {
                        if( !locIt->second[ j ].empty() )
                        {
                            trigger.locatorNames.push_back( locIt->second[ j ] );
                        }
                    }
                }
                triggerDefs[ name ] = trigger;
            }
        }

        for( std::size_t i = 0; i < links.size() && sActions.size() < 16; ++i )
        {
            std::map< std::string, Block >::const_iterator tr =
                triggerDefs.find( links[ i ].trigger );
            std::map< std::string, ActionDef >::const_iterator ac =
                actionDefs.find( links[ i ].action );
            if( tr == triggerDefs.end() || ac == actionDefs.end() )
            {
                continue;
            }
            CustomTriggerActionsHack::TriggerAction out;
            CopyText( out.triggerName, sizeof( out.triggerName ), tr->second.name );
            out.locatorType = tr->second.locatorType;
            out.numLocatorNames = 0;
            for( std::size_t j = 0; j < tr->second.locatorNames.size() && out.numLocatorNames < 8; ++j )
            {
                CopyText( out.locatorNames[ out.numLocatorNames ],
                          sizeof( out.locatorNames[ out.numLocatorNames ] ),
                          tr->second.locatorNames[ j ] );
                ++out.numLocatorNames;
            }
            CopyText( out.actionName, sizeof( out.actionName ), links[ i ].action );
            CopyText( out.actionType, sizeof( out.actionType ), ac->second.type );
            out.actionValue = ac->second.value;
            CopyText( out.conditionName, sizeof( out.conditionName ), links[ i ].condition );
            std::map< std::string, std::string >::const_iterator cond =
                conditionTypes.find( links[ i ].condition );
            if( cond != conditionTypes.end() )
                CopyText( out.conditionType, sizeof( out.conditionType ), cond->second );
            sActions.push_back( out );
        }
    }
}

int CustomTriggerActionsHack::GetTriggerActions( TriggerAction* out,
                                                 int maxOut )
{
    if( out == NULL || maxOut <= 0 )
    {
        return 0;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    int count = 0;
    for( std::size_t i = 0; i < sActions.size() && count < maxOut; ++i )
    {
        out[ count++ ] = sActions[ i ];
    }
    return count;
}
