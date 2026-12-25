#include <modhacks/hacks/IncreasedVideoResolutionSupportHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

bool IncreasedVideoResolutionSupportHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::IncreasedVideoResolutionSupport );
}
