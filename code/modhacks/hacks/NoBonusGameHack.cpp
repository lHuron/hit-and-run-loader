#include <modhacks/hacks/NoBonusGameHack.h>

#include <MobileModLoader.h>
#include <ModHackIds.h>

bool NoBonusGameHack::IsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::NoBonusGame );
}
