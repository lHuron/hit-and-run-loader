#ifndef MOBILE_MOD_LOADER_UI_H
#define MOBILE_MOD_LOADER_UI_H

#include "MobileModLoader.h"

struct SDL_Window;

namespace MobileModLoader
{
    namespace Ui
    {
        // Shows the Mobile Mod Loader interface and blocks until the user
        // presses JUGAR (or the window is closed). Returns true when the UI
        // was displayed, false when it could not be initialized.
        //
        // It never starts a second engine instance: returning from this
        // function lets the existing game flow continue.
        bool Run( ModManager& mods, SDL_Window* window );
    }
}

#endif // MOBILE_MOD_LOADER_UI_H
