#include <modhacks/hacks/CustomTrafficSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cstdlib>
#include <mutex>
#include <string>

namespace
{
    struct Config
    {
        Config()
            : hasAllocated( false ), allocated( 0 ),
              hasMax( false ), maxTraffic( 0 ),
              hasOnFoot( false ), maxOnFoot( 0 )
        {
        }
        bool hasAllocated;
        int allocated;
        bool hasMax;
        int maxTraffic;
        bool hasOnFoot;
        int maxOnFoot;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    Config sConfig;

    bool ParseAmount( const std::string& text, int minimum, int maximum,
                      int& out )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < minimum || parsed > maximum )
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
        sConfig = Config();

        std::string xml;
        if( !MobileModLoader::GetHackFileText( "CustomTrafficSupport.xml",
                                               xml ) )
        {
            return;
        }
        ModHack::XmlTag tag;
        std::size_t pos = 0;
        bool dynamicOk = true;
        while( ModHack::NextXmlTag( xml, pos, tag ) )
        {
            if( tag.closing )
            {
                continue;
            }
            const std::string name = ModHack::ToLower( tag.name );
            std::string value;
            if( name == "dynamictraffic" )
            {
                if( ModHack::GetXmlAttribute( tag, "Type", value ) )
                {
                    const std::string type = ModHack::ToLower( value );
                    if( type != "slots" && type != "amount" )
                    {
                        dynamicOk = false;
                    }
                }
            }
            else if( name == "allocatedcars" )
            {
                int amount = 0;
                if( ModHack::GetXmlAttribute( tag, "Amount", value ) &&
                    ParseAmount( value, 1, 64, amount ) )
                {
                    sConfig.hasAllocated = true;
                    sConfig.allocated = amount;
                }
            }
            else if( name == "maxtraffic" )
            {
                int amount = 0;
                if( ModHack::GetXmlAttribute( tag, "Amount", value ) &&
                    ParseAmount( value, 0, 64, amount ) )
                {
                    sConfig.hasMax = true;
                    sConfig.maxTraffic = amount;
                }
            }
            else if( name == "maxtrafficonfoot" )
            {
                int amount = 0;
                if( ModHack::GetXmlAttribute( tag, "Amount", value ) &&
                    ParseAmount( value, 0, 64, amount ) )
                {
                    sConfig.hasOnFoot = true;
                    sConfig.maxOnFoot = amount;
                }
            }
        }
        if( !dynamicOk )
        {
            // Only the launcher's slot-based traffic allocation is supported.
            sConfig = Config();
        }
    }
}

int CustomTrafficSupportHack::GetAllocatedCars( int fallback )
{
    if( fallback < 1 )
    {
        fallback = 1;
    }
    if( fallback > 64 )
    {
        fallback = 64;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sConfig.hasAllocated )
    {
        return fallback;
    }
    int value = sConfig.allocated;
    if( value < 1 ) value = 1;
    if( value > 64 ) value = 64;
    return value;
}

int CustomTrafficSupportHack::GetMaxTraffic( int fallback )
{
    if( fallback < 0 ) fallback = 0;
    if( fallback > 64 ) fallback = 64;
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sConfig.hasMax ) return fallback;
    int value = sConfig.maxTraffic;
    if( value < 0 ) value = 0;
    if( value > 64 ) value = 64;
    return value;
}

int CustomTrafficSupportHack::GetMaxTrafficOnFoot( int fallback )
{
    if( fallback < 0 ) fallback = 0;
    if( fallback > 64 ) fallback = 64;
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( !sConfig.hasOnFoot ) return fallback;
    int value = sConfig.maxOnFoot;
    if( value < 0 ) value = 0;
    if( value > 64 ) value = 64;
    return value;
}
