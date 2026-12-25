#include <modhacks/hacks/RestoreWaspDestroyDialogHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <mutex>
#include <string>
#include <vector>

namespace
{
    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sDisableObjectDestroyDialog = false;

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sDisableObjectDestroyDialog = false;

        const bool requested =
            MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::RestoreWaspDestroyDialog );
        if( !MobileModLoader::IsBuiltinHackEnabled(
                ModHackIds::RestoreWaspDestroyDialog, requested ) )
        {
            return;
        }
        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "RestoreWaspDestroyDialog.ini",
                                               entries ) )
        {
            return;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( !ModHack::EqualsCaseInsensitive( entries[ i ].key,
                                                 "DisableObjectDestroyDialog" ) )
            {
                continue;
            }
            const std::string lower = ModHack::ToLower( entries[ i ].value );
            if( lower == "1" || lower == "true" || lower == "yes" ||
                lower == "on" )
            {
                sDisableObjectDestroyDialog = true;
            }
            else if( lower == "0" || lower == "false" || lower == "no" ||
                     lower == "off" )
            {
                sDisableObjectDestroyDialog = false;
            }
        }
    }
}

bool RestoreWaspDestroyDialogHack::IsEnabled()
{
    const bool requested =
        MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::RestoreWaspDestroyDialog );
    return MobileModLoader::IsBuiltinHackEnabled(
        ModHackIds::RestoreWaspDestroyDialog, requested );
}

bool RestoreWaspDestroyDialogHack::IsObjectDestroyDialogDisabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sDisableObjectDestroyDialog;
}
