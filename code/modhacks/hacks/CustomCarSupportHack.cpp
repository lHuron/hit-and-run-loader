#include <modhacks/hacks/CustomCarSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>

#include <cstdlib>
#include <map>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace
{
    struct FakeWheelTemplate
    {
        FakeWheelTemplate()
            : copyRotation( -1 ), copySkidMarks( -1 ),
              steeringMultiplier( 1.0f )
        {
        }

        std::string name;
        std::string joint;
        int copyRotation;
        std::vector< int > copySuspension;
        int copySkidMarks;
        float steeringMultiplier;
    };

    struct CarSettings
    {
        CarSettings()
            : hasIndex( false ), index( 0 ),
              noHusk( false ), isHusk( false ), hasHusk( false ),
              rearWheelSparks( false ), noBumperCam( false ),
              noSkid( false ), noFrontSkid( false ),
              rearWidthMultiplier( 1.0f ), frontWidthMultiplier( 1.0f )
        {
        }

        bool hasIndex;
        int index;
        bool noHusk;
        bool isHusk;
        bool hasHusk;
        std::string husk;
        bool rearWheelSparks;
        bool noBumperCam;
        bool noSkid;
        bool noFrontSkid;
        float rearWidthMultiplier;
        float frontWidthMultiplier;
        std::vector< std::string > fakeWheelNames;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    std::map< std::string, CarSettings > sCars;
    std::map< std::string, FakeWheelTemplate > sFakeWheels;

    float ParseMultiplier( const std::string& text, float fallback )
    {
        char* end = NULL;
        const double parsed = std::strtod( text.c_str(), &end );
        if( end == text.c_str() || *end != '\0' ||
            parsed < 0.0 || parsed > 10.0 )
        {
            return fallback;
        }
        return static_cast< float >( parsed );
    }

    int ParseInt( const std::string& text, int fallback, int minimum,
                  int maximum )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            parsed < minimum || parsed > maximum )
        {
            return fallback;
        }
        return static_cast< int >( parsed );
    }

    int ParseWheelIndex( const std::string& text, int fallback )
    {
        char* end = NULL;
        const long parsed = std::strtol( text.c_str(), &end, 10 );
        if( end != text.c_str() && *end == '\0' )
        {
            if( parsed >= 0 && parsed < 4 )
            {
                return static_cast< int >( parsed );
            }
        }
        // Some mods use CopySkidMarks=1 as a simple boolean.
        if( ModHack::IsTruthy( text ) )
        {
            return 0;
        }
        return fallback;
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
        sCars.clear();
        sFakeWheels.clear();

        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomCarSupport.ini",
                                              entries ) )
        {
            return;
        }

        // [FakeWheel] sections are repeated; group entries by sectionIndex.
        std::map< unsigned int, FakeWheelTemplate > fakeTemplates;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const std::string section =
                ModHack::ToLower( entries[ i ].section );
            const std::string key = ModHack::ToLower( entries[ i ].key );

            if( section == "fakewheel" )
            {
                FakeWheelTemplate& wheel = fakeTemplates[ entries[ i ].sectionIndex ];
                if( key == "name" )
                {
                    wheel.name = entries[ i ].value;
                }
                else if( key == "joint" )
                {
                    wheel.joint = entries[ i ].value;
                }
                else if( key == "copyrotation" )
                {
                    wheel.copyRotation =
                        ParseWheelIndex( entries[ i ].value, wheel.copyRotation );
                }
                else if( key == "copysuspension" )
                {
                    const int wheelIndex =
                        ParseWheelIndex( entries[ i ].value, -1 );
                    if( wheelIndex >= 0 )
                    {
                        wheel.copySuspension.push_back( wheelIndex );
                    }
                }
                else if( key == "copyskidmarks" )
                {
                    wheel.copySkidMarks =
                        ParseWheelIndex( entries[ i ].value, wheel.copySkidMarks );
                }
                else if( key == "steeringmultiplier" )
                {
                    wheel.steeringMultiplier =
                        ParseMultiplier( entries[ i ].value,
                                         wheel.steeringMultiplier );
                }
                continue;
            }

            if( section.empty() )
            {
                continue;
            }
            if( key == "index" )
            {
                CarSettings& car = sCars[ section ];
                const int parsed = ParseInt( entries[ i ].value, -1, 0, 255 );
                if( parsed >= 0 )
                {
                    car.hasIndex = true;
                    car.index = parsed;
                }
            }
            else if( key == "nohusk" )
            {
                sCars[ section ].noHusk = ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "ishusk" )
            {
                sCars[ section ].isHusk = ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "husk" )
            {
                CarSettings& car = sCars[ section ];
                if( !entries[ i ].value.empty() )
                {
                    car.hasHusk = true;
                    car.husk = entries[ i ].value;
                }
            }
            else if( key == "rearwheelsparks" )
            {
                sCars[ section ].rearWheelSparks =
                    ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "nobumpercam" )
            {
                sCars[ section ].noBumperCam =
                    ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "fakewheel" )
            {
                if( !entries[ i ].value.empty() )
                {
                    sCars[ section ].fakeWheelNames.push_back( entries[ i ].value );
                }
            }
            else if( key == "noskidmarks" )
            {
                sCars[ section ].noSkid = ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "nofrontskid" || key == "nofrontskidmarks" )
            {
                sCars[ section ].noFrontSkid =
                    ModHack::IsTruthy( entries[ i ].value );
            }
            else if( key == "rearskidmarkwidthmultiplier" )
            {
                CarSettings& car = sCars[ section ];
                car.rearWidthMultiplier =
                    ParseMultiplier( entries[ i ].value,
                                     car.rearWidthMultiplier );
            }
            else if( key == "frontskidmarkwidthmultiplier" )
            {
                CarSettings& car = sCars[ section ];
                car.frontWidthMultiplier =
                    ParseMultiplier( entries[ i ].value,
                                     car.frontWidthMultiplier );
            }
        }

        for( std::map< unsigned int, FakeWheelTemplate >::const_iterator it =
                 fakeTemplates.begin(); it != fakeTemplates.end(); ++it )
        {
            if( it->second.name.empty() || it->second.joint.empty() )
            {
                continue;
            }
            sFakeWheels[ ModHack::ToLower( it->second.name ) ] = it->second;
        }
    }

    void FillInfo( const CarSettings& car, CustomCarSupportHack::CarInfo& info )
    {
        info.hasIndex = car.hasIndex;
        info.index = car.index;
        info.noHusk = car.noHusk;
        info.isHusk = car.isHusk;
        info.hasHusk = car.hasHusk;
        info.husk = car.husk;
        info.rearWheelSparks = car.rearWheelSparks;
        info.noBumperCam = car.noBumperCam;
        info.noSkid = car.noSkid;
        info.noFrontSkid = car.noFrontSkid;
        info.rearWidthMultiplier = car.rearWidthMultiplier;
        info.frontWidthMultiplier = car.frontWidthMultiplier;
        info.fakeWheels.clear();
        for( std::size_t i = 0; i < car.fakeWheelNames.size(); ++i )
        {
            const std::string key = ModHack::ToLower( car.fakeWheelNames[ i ] );
            const std::map< std::string, FakeWheelTemplate >::const_iterator
                it = sFakeWheels.find( key );
            if( it == sFakeWheels.end() )
            {
                continue;
            }
            CustomCarSupportHack::FakeWheel wheel;
            wheel.joint = it->second.joint;
            wheel.copyRotation = it->second.copyRotation;
            wheel.copySuspension = it->second.copySuspension;
            wheel.copySkidMarks = it->second.copySkidMarks;
            wheel.steeringMultiplier = it->second.steeringMultiplier;
            info.fakeWheels.push_back( wheel );
        }
    }
}

bool CustomCarSupportHack::GetCarInfo( const char* carName, CarInfo& info )
{
    info = CarInfo();
    if( carName == NULL || carName[ 0 ] == '\0' )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    const std::map< std::string, CarSettings >::const_iterator it =
        sCars.find( ModHack::ToLower( std::string( carName ) ) );
    if( it == sCars.end() )
    {
        return false;
    }
    FillInfo( it->second, info );
    return true;
}

bool CustomCarSupportHack::GetSkidSettings(
    const char* carName, bool& noSkid, bool& noFrontSkid,
    float& rearWidthMultiplier, float& frontWidthMultiplier )
{
    noSkid = false;
    noFrontSkid = false;
    rearWidthMultiplier = 1.0f;
    frontWidthMultiplier = 1.0f;
    CarInfo info;
    if( !GetCarInfo( carName, info ) )
    {
        return false;
    }
    noSkid = info.noSkid;
    noFrontSkid = info.noFrontSkid;
    rearWidthMultiplier = info.rearWidthMultiplier;
    frontWidthMultiplier = info.frontWidthMultiplier;
    return true;
}

bool CustomCarSupportHack::GetIndex( const char* carName, int& index )
{
    index = 0;
    CarInfo info;
    if( !GetCarInfo( carName, info ) || !info.hasIndex )
    {
        return false;
    }
    index = info.index;
    return true;
}

bool CustomCarSupportHack::GetHuskName( const char* carName,
                                        std::string& huskName )
{
    huskName.clear();
    CarInfo info;
    if( !GetCarInfo( carName, info ) || !info.hasHusk )
    {
        return false;
    }
    huskName = info.husk;
    return true;
}

bool CustomCarSupportHack::IsNoHusk( const char* carName )
{
    CarInfo info;
    return GetCarInfo( carName, info ) && info.noHusk;
}

bool CustomCarSupportHack::IsHuskName( const char* carName )
{
    CarInfo info;
    return GetCarInfo( carName, info ) && info.isHusk;
}

bool CustomCarSupportHack::IsHuskIndex( int index )
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    for( std::map< std::string, CarSettings >::const_iterator it =
             sCars.begin(); it != sCars.end(); ++it )
    {
        if( it->second.isHusk && it->second.hasIndex &&
            it->second.index == index )
        {
            return true;
        }
    }
    return false;
}

bool CustomCarSupportHack::HasRearWheelSparks( const char* carName )
{
    CarInfo info;
    return GetCarInfo( carName, info ) && info.rearWheelSparks;
}

bool CustomCarSupportHack::IsNoBumperCam( const char* carName )
{
    CarInfo info;
    return GetCarInfo( carName, info ) && info.noBumperCam;
}
