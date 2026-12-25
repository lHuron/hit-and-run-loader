#ifndef MODHACKS_CUSTOMTRAFFICSUPPORTHACK_H
#define MODHACKS_CUSTOMTRAFFICSUPPORTHACK_H

//=============================================================================
// Custom Traffic Support hack (CustomTrafficSupport.xml)
//=============================================================================

class CustomTrafficSupportHack
{
public:
    static int GetAllocatedCars( int fallback );
    static int GetMaxTraffic( int fallback );
    static int GetMaxTrafficOnFoot( int fallback );
};

#endif // MODHACKS_CUSTOMTRAFFICSUPPORTHACK_H
