#ifndef MOBILE_MOD_LOADER_LOG_H
#define MOBILE_MOD_LOADER_LOG_H

//=============================================================================
// Mobile Mod Loader - logging
//
// Small wrapper around platform logging. Callers pass the complete message,
// including the "[MobileModLoader]" prefix, so the exact same text appears in
// Logcat and in desktop builds.
//=============================================================================

namespace MobileModLoader
{
    namespace Log
    {
        void Info( const char* format, ... );
        void Error( const char* format, ... );
    }
}

#endif // MOBILE_MOD_LOADER_LOG_H
