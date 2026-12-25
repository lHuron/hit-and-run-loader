#ifndef MODHACKS_CUSTOMMAINMENUITEMSHACK_H
#define MODHACKS_CUSTOMMAINMENUITEMSHACK_H

//=============================================================================
// CustomMainMenuItems capability and NoSavedGames helper.
//
// CustomMainMenuItems is a launcher "HackRequire" capability used by hacks
// such as NoSavedGames to hide or adjust menu entries. The current port uses
// it to remove Load/Resume from the main menu and disable Save in pause.
//=============================================================================

class CustomMainMenuItemsHack
{
public:
    static bool IsEnabled();
    static bool IsNoSavedGamesEnabled();
    static bool ShouldHideSaveLoadMenuItems();
};

#endif // MODHACKS_CUSTOMMAINMENUITEMSHACK_H
