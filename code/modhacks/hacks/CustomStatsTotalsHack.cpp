#include <modhacks/hacks/CustomStatsTotalsHack.h>

#include <MobileModLoader.h>

#include <mutex>
#include <string>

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
        std::string text;
        sEnabled = MobileModLoader::GetHackFileText( "CustomStatsTotals.ini",
                                                     text );
    }
}

bool CustomStatsTotalsHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}
