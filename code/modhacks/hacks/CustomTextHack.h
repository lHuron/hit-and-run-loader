#ifndef CUSTOMTEXTHACK_H
#define CUSTOMTEXTHACK_H

//=============================================================================
// Custom Text hack
//
// Overrides text bible strings with the values from a mod's
// CustomText/<language>.ini. Only enabled mods contribute and the highest
// load priority wins for each string ID.
//
// The cache is invalidated when the language or the published mod content
// revision changes. Retired buffers are kept alive because the renderer may
// still hold the pointer returned by an earlier call.
//=============================================================================

#include <p3d/plat_types.hpp>

#include <map>
#include <mutex>
#include <string>
#include <vector>

class CustomTextHack
{
public:
    // Language file stem ("English", "French", "German", "Spanish").
    static void SetLanguage( const char* language );

    // Returns the override for a string ID, or NULL when no enabled mod
    // provides one.
    static P3D_UNICODE* GetOverride( const char* stringID );

private:
    typedef std::map< std::string, std::vector< P3D_UNICODE > > OverrideMap;

    static std::mutex sMutex;
    static unsigned long long sRevision;
    static std::string sLanguage;
    static OverrideMap sCache;
    static std::vector< OverrideMap > sRetired;
};

#endif // CUSTOMTEXTHACK_H
