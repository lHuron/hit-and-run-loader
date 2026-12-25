#include <modhacks/hacks/CustomSaveDataHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

bool CustomSaveDataHack::IsCustomSaveDataEnabled()
{
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::CustomSaveData, false ) )
    {
        return true;
    }
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::PerLevelCoinCount, false ) )
    {
        return true;
    }
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::CustomModSaveData, false ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomSaveData ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomSaveData ) )
    {
        return true;
    }
    return false;
}

bool CustomSaveDataHack::IsCustomModSaveDataEnabled()
{
    if( ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::CustomModSaveData, false ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequiredByEnabledMod(
            ModHackIds::CustomModSaveData ) )
    {
        return true;
    }
    if( MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomModSaveData ) )
    {
        return true;
    }
    return false;
}
