#ifndef MODHACKS_CUSTOMCARSUPPORTHACK_H
#define MODHACKS_CUSTOMCARSUPPORTHACK_H

//=============================================================================
// Custom Car Support hack
//
// Parses CustomCarSupport.ini:
//   [FakeWheel] templates (Name, Joint, CopyRotation, CopySuspension,
//                CopySkidMarks, SteeringMultiplier) and per-car sections
//   (Index, Husk, NoHusk, IsHusk, NoBumperCam, RearWheelSparks, FakeWheel,
//    NoSkidMarks, NoFrontSkid, Rear/FrontSkidMarkWidthMultiplier).
//=============================================================================

#include <string>
#include <vector>

class CustomCarSupportHack
{
public:
    struct FakeWheel
    {
        FakeWheel()
            : copyRotation( -1 ), copySkidMarks( -1 ),
              steeringMultiplier( 1.0f )
        {
        }

        std::string joint;
        int copyRotation;              // source wheel index or -1
        std::vector< int > copySuspension; // source wheel indices
        int copySkidMarks;             // source wheel index or -1
        float steeringMultiplier;
    };

    struct CarInfo
    {
        CarInfo()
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
        std::vector< FakeWheel > fakeWheels;
    };

    static bool GetCarInfo( const char* carName, CarInfo& info );

    static bool GetSkidSettings( const char* carName, bool& noSkid,
                                 bool& noFrontSkid, float& rearWidthMultiplier,
                                 float& frontWidthMultiplier );

    static bool GetIndex( const char* carName, int& index );
    static bool GetHuskName( const char* carName, std::string& huskName );
    static bool IsNoHusk( const char* carName );
    static bool IsHuskName( const char* carName );
    static bool IsHuskIndex( int index );
    static bool HasRearWheelSparks( const char* carName );
    static bool IsNoBumperCam( const char* carName );
};

#endif // MODHACKS_CUSTOMCARSUPPORTHACK_H
