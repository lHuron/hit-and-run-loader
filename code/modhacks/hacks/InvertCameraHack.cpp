#include <modhacks/hacks/InvertCameraHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <mutex>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sEnabled = ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::InvertCameraControls, false );
    }
}

bool InvertCameraHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}
