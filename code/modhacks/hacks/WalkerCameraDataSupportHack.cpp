#include <modhacks/hacks/WalkerCameraDataSupportHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

bool WalkerCameraDataSupportHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::WalkerCameraDataSupport );
}
