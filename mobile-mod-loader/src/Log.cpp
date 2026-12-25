#include "Log.h"

#include <cstdarg>
#include <cstdio>

#if defined( __ANDROID__ )
#include <android/log.h>
#endif

namespace
{
#if defined( __ANDROID__ )
    const char* const kTag = "MobileModLoader";
#endif

    void VLog( int priority, const char* format, va_list args )
    {
#if defined( __ANDROID__ )
        __android_log_vprint( priority, kTag, format, args );
#else
        (void)priority;
        std::vfprintf( stderr, format, args );
        std::fputc( '\n', stderr );
#endif
    }
}

namespace MobileModLoader
{
    namespace Log
    {
        void Info( const char* format, ... )
        {
            va_list args;
            va_start( args, format );
#if defined( __ANDROID__ )
            VLog( ANDROID_LOG_INFO, format, args );
#else
            VLog( 0, format, args );
#endif
            va_end( args );
        }

        void Error( const char* format, ... )
        {
            va_list args;
            va_start( args, format );
#if defined( __ANDROID__ )
            VLog( ANDROID_LOG_ERROR, format, args );
#else
            VLog( 0, format, args );
#endif
            va_end( args );
        }
    }
}
