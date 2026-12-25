#include <modhacks/hacks/NoMainMenuCameraAnimationsHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

bool NoMainMenuCameraAnimationsHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::NoMainMenuCameraAnimations );
}
