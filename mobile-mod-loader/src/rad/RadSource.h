#ifndef MOBILE_MOD_LOADER_RAD_SOURCE_H
#define MOBILE_MOD_LOADER_RAD_SOURCE_H

#include <memory>
#include <string>

struct MML_RadSource;

// C interface used by RAD. The struct stays opaque on both sides.
extern "C"
{
    // 1 = source created, 0 = path does not belong to a mod,
    // -1 = path belongs to a mod but cannot be served (for example > 4 GiB),
    // 2 = open `rewrittenPath` instead (a mod redirect to an original game
    //     file; outSource/outSize are untouched).
    int MML_RadSourceCreate( const char* radPath,
                             const char* driveName,
                             MML_RadSource** outSource,
                             unsigned int* outSize,
                             char* rewrittenPath,
                             unsigned int rewrittenCapacity );

    // Serves the original path directly from the VFS (no redirects or path
    // handlers). Used as a last-resort fallback after a failed redirect.
    int MML_RadSourceCreateRaw( const char* radPath,
                                MML_RadSource** outSource,
                                unsigned int* outSize );

    // Reads exactly bytesToRead bytes at `position`, zero-filling the part
    // that lies past the logical end of the file (RAD may round reads up to
    // the next sector). Returns false on a real I/O error.
    bool MML_RadSourceRead( MML_RadSource* source,
                            unsigned int position,
                            void* buffer,
                            unsigned int bytesToRead );

    void MML_RadSourceRelease( MML_RadSource* source );
}

namespace MobileModLoader
{
    class VfsSnapshot;

    namespace Lua
    {
        class ModRedirectMap;
        class PathHandlerHost;
    }

    enum RadSourceStatus
    {
        RadSourceFailed = -1,   // path belongs to a mod but cannot be served
        RadSourceNotHandled = 0, // path does not belong to a mod
        RadSourceCreated = 1
    };

    // Per-handler Lua instruction budget used by the real RAD callback.
    // Large map/zone P3D handlers (FTSIY's HandleP3D) legitimately execute
    // several million VM instructions to parse and rebuild a level file, so
    // the old 1M safety limit made real map mods fall back to raw/missing
    // files on device. This still stops runaway `while true do end` scripts.
    const unsigned long long kRadHandlerInstructionLimit = 50000000ULL;

    // Testable core of MML_RadSourceCreate: uses an explicit snapshot instead
    // of the registry singleton. On success the caller owns *outSource.
    RadSourceStatus CreateRadSource( const std::shared_ptr< const VfsSnapshot >& snapshot,
                                     const std::string& path,
                                     MML_RadSource** outSource,
                                     unsigned int* outSize,
                                     std::string& error );

    // Same, but consults the mod redirect/handler map first. A redirect is
    // only applied when its destination is served by the VFS (merged game
    // paths or /Mods/<mod>/ entries); a destination that belongs to the
    // original game files is returned through `rewrittenPath` (engine-style
    // relative path) so RAD can open it, and the status is RadSourceNotHandled.
    // Other failures fall back to the original path.
    // Handler scripts run through `handlers`, with `path` as GetPath().
    RadSourceStatus CreateRadSourceWithMods(
        const std::shared_ptr< const VfsSnapshot >& snapshot,
        const std::shared_ptr< const Lua::ModRedirectMap >& redirects,
        Lua::PathHandlerHost* handlers,
        const std::string& path,
        MML_RadSource** outSource,
        unsigned int* outSize,
        std::string& error,
        std::string* rewrittenPath = NULL );

    // Installs the callbacks in RAD when radcore is linked into this binary.
    // Without radcore (unit tests) it is a no-op.
    void InstallRadSource();
}

#endif // MOBILE_MOD_LOADER_RAD_SOURCE_H
