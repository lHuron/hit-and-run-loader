#include <modhacks/hacks/CustomMainMenuItemsHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

bool CustomMainMenuItemsHack::IsEnabled()
{
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::CustomMainMenuItems, false ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomMainMenuItems ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomMainMenuItems ) )
    {
        return true;
    }
    return IsNoSavedGamesEnabled();
}

bool CustomMainMenuItemsHack::IsNoSavedGamesEnabled()
{
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::NoSavedGames, false ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::NoSavedGames ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::NoSavedGames ) )
    {
        return true;
    }
    return false;
}

bool CustomMainMenuItemsHack::ShouldHideSaveLoadMenuItems()
{
    return IsNoSavedGamesEnabled() && IsEnabled();
}
