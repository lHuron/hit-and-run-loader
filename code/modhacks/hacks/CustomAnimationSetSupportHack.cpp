#include <modhacks/hacks/CustomAnimationSetSupportHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

bool CustomAnimationSetSupportHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::CustomAnimationSetSupport );
}
