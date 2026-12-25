#include "RadSource.h"
#include "MobileModLoader.h"
#include "ModHackIds.h"

#include "Log.h"
#include "lua/LuaModContext.h"
#include "lua/LuaRedirect.h"
#include "util/PathUtils.h"
#include "vfs/BaseGameFiles.h"
#include "vfs/ModContentRegistry.h"
#include "vfs/VfsSnapshot.h"

#include <cstring>
#include <limits>
#include <memory>
#include <new>

// The VFS-backed source is owned by RAD's radFile while it is open.
struct MML_RadSource
{
    MML_RadSource() : hasGeneratedContent( false ) {}

    MobileModLoader::VfsFileHandle handle;
    bool hasGeneratedContent;
    std::string generatedContent;
};

#if defined( __GNUC__ )
// radcore provides this symbol; unit tests link without radcore, so the
// reference must stay weak and optional.
extern "C" void radFileSetVfsSourceCallbacks(
    int (*create)( const char*, const char*, MML_RadSource**, unsigned int*,
                   char*, unsigned int ),
    bool (*read)( MML_RadSource*, unsigned int, void*, unsigned int ),
    void (*release)( MML_RadSource* ) ) __attribute__( ( weak ) );
extern "C" void radFileSetVfsRawCallback(
    int (*create)( const char*, MML_RadSource**, unsigned int* ) )
    __attribute__( ( weak ) );
#endif

namespace MobileModLoader
{
    // Implemented in MobileModLoader.cpp. Keeps the codec hook optional so
    // the loader (and its host tests) stay independent from FFmpeg.
    bool ApplyModFileTransformHook( const std::string& gamePath,
                                    const std::string& requestedFormat,
                                    const std::vector< unsigned char >& input,
                                    std::string& output );

    namespace
    {
        // Guards against a path handler that somehow triggers another RAD
        // open on the same thread: the nested request must not run Lua again.
        thread_local int s_HandlerDepth = 0;

        bool SplitModTarget( const std::string& path, std::string& modFileName,
                             std::string& entryPath )
        {
            std::string value = path;
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                if( value[ i ] == '\\' )
                {
                    value[ i ] = '/';
                }
            }
            if( !value.empty() && value[ 0 ] == '/' )
            {
                value.erase( 0, 1 );
            }
            if( !PathUtils::StartsWithCaseInsensitive( value, "mods/" ) )
            {
                return false;
            }
            value.erase( 0, 5 );
            const std::size_t slash = value.find( '/' );
            if( slash == std::string::npos || slash == 0 )
            {
                return false;
            }
            modFileName = value.substr( 0, slash );
            entryPath = value.substr( slash + 1 );
            return !entryPath.empty();
        }

        bool NormalizeGameTarget( const std::string& path, std::string& normalized )
        {
            std::string value = path;
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                if( value[ i ] == '\\' )
                {
                    value[ i ] = '/';
                }
            }
            if( !value.empty() && value[ 0 ] == '/' )
            {
                value.erase( 0, 1 );
            }
            if( PathUtils::StartsWithCaseInsensitive( value, "gamedata/" ) )
            {
                value.erase( 0, 9 );
            }
            return PathUtils::NormalizeVirtualPath( value, normalized );
        }

        // The launcher's path handlers see the canonical case of the matched
        // file inside the mounted mods (for example FCM stores
        // CustomFiles/art/L3_TERRA.p3d as uppercase L even though the engine
        // requests art\l3_TERRA.p3d). Lua patterns are case-sensitive:
        // SetLevel.lua matches "L(%d)_TERRA" and HandleCars/HandleLevels rely
        // on the stored case of their keys. Reuse the winning VFS entry's
        // spelling when GetPath() is handed to a handler, but keep the
        // original request untouched for RAD fallback/base lookups.
        std::string CanonicalHandlerPath(
            const std::shared_ptr< const VfsSnapshot >& snapshot,
            const std::string& path )
        {
            if( !snapshot )
            {
                return path;
            }
            std::string modFileName;
            std::string entryPath;
            VfsFile resolved;
            bool found = false;
            if( SplitModTarget( path, modFileName, entryPath ) )
            {
                found = snapshot->ResolveModEntry( modFileName, entryPath, resolved );
            }
            else
            {
                std::string normalized;
                found = NormalizeGameTarget( path, normalized ) &&
                        snapshot->Resolve( normalized, resolved );
            }
            if( !found || resolved.generated || resolved.path.empty() ||
                resolved.path[ 0 ] == '/' )
            {
                return path;
            }
            for( std::size_t i = 0; i < resolved.path.size(); ++i )
            {
                if( resolved.path[ i ] == '/' )
                {
                    resolved.path[ i ] = '\\';
                }
            }
            return resolved.path;
        }

        bool ResolveAny( const std::shared_ptr< const VfsSnapshot >& snapshot,
                         const std::string& path, VfsFile& out )
        {
            std::string modFileName;
            std::string entryPath;
            if( SplitModTarget( path, modFileName, entryPath ) )
            {
                return snapshot->ResolveModEntry( modFileName, entryPath, out );
            }
            std::string normalized;
            return NormalizeGameTarget( path, normalized ) &&
                   snapshot->Resolve( normalized, out );
        }

        bool OpenAny( const std::shared_ptr< const VfsSnapshot >& snapshot,
                      const std::string& path, VfsFileHandle& out,
                      std::string& error )
        {
            std::string modFileName;
            std::string entryPath;
            if( SplitModTarget( path, modFileName, entryPath ) )
            {
                return VfsSnapshot::OpenModEntry( snapshot, modFileName, entryPath,
                                                  out, error );
            }
            std::string normalized;
            if( !NormalizeGameTarget( path, normalized ) )
            {
                error = "invalid VFS path: " + path;
                return false;
            }
            return VfsSnapshot::Open( snapshot, normalized, out, error );
        }

        // Converts a redirect destination to the path RAD itself uses
        // (relative to the drive, '\\' separators, original case). Returns
        // false for destinations RAD must not open directly: /Mods entries
        // (only the VFS can serve them), /UserData and anything unsafe.
        bool ToEnginePath( const std::string& target, std::string& enginePath )
        {
            enginePath.clear();
            std::string value = target;
            for( std::size_t i = 0; i < value.size(); ++i )
            {
                if( value[ i ] == '\\' )
                {
                    value[ i ] = '/';
                }
            }
            if( !value.empty() && value[ 0 ] == '/' )
            {
                value.erase( 0, 1 );
            }
            if( PathUtils::StartsWithCaseInsensitive( value, "gamedata/" ) )
            {
                value.erase( 0, 9 );
            }
            if( PathUtils::StartsWithCaseInsensitive( value, "mods/" ) )
            {
                return false; // a mod entry, not a drive file
            }

            std::string normalized;
            if( !PathUtils::NormalizeVirtualPath( value, normalized ) )
            {
                return false;
            }
            if( PathUtils::StartsWithCaseInsensitive( normalized, "userdata/" ) )
            {
                return false;
            }

            for( std::size_t i = 0; i < normalized.size(); ++i )
            {
                enginePath += normalized[ i ] == '/' ? '\\' : normalized[ i ];
            }
            return true;
        }

        bool SamePath( const std::string& a, const std::string& b )
        {
            return Lua::ModRedirectMap::NormalizePath( a ) ==
                   Lua::ModRedirectMap::NormalizePath( b );
        }

        bool EndsWithRsd( const std::string& path, std::string& base )
        {
            if( path.size() <= 4 )
            {
                return false;
            }
            const std::string tail = PathUtils::ToLowerAscii(
                path.substr( path.size() - 4 ) );
            if( tail != ".rsd" )
            {
                return false;
            }
            base = path.substr( 0, path.size() - 4 );
            return true;
        }

        // OggVorbisSupport: the launcher declares [RedirectedExtensions]
        // .rsd=.ogg. When an enabled mod requires that hack and ships the
        // .ogg counterpart, convert it to an RSD byte stream through the
        // game-provided codec hook; otherwise leave the original file alone.
        bool TryOggVorbisRedirect( const std::shared_ptr< const VfsSnapshot >& snapshot,
                                   const std::string& effectivePath,
                                   std::string& generatedContent,
                                   std::string& error )
        {
            std::string base;
            if( !EndsWithRsd( effectivePath, base ) )
            {
                return false;
            }
            if( !IsHackRequestedByEnabledMod( ModHackIds::OggVorbisSupport ) )
            {
                return false;
            }
            const std::string oggPath = base + ".ogg";
            VfsFile oggFile;
            if( !ResolveAny( snapshot, oggPath, oggFile ) )
            {
                return false;
            }
            if( oggFile.size > 16ull * 1024ull * 1024ull )
            {
                Log::Info( "[MobileModLoader] OggVorbis source too large: '%s'",
                           oggPath.c_str() );
                return false;
            }
            VfsFileHandle handle;
            std::string openError;
            if( !OpenAny( snapshot, oggPath, handle, openError ) )
            {
                error = openError;
                return false;
            }
            std::vector< unsigned char > input;
            if( !handle.Read( input, openError ) )
            {
                error = openError;
                return false;
            }
            std::string output;
            if( !ApplyModFileTransformHook( effectivePath, "rsd", input,
                                            output ) )
            {
                Log::Info( "[MobileModLoader] OggVorbis transform unavailable for '%s'",
                           effectivePath.c_str() );
                return false;
            }
            generatedContent = output;
            Log::Info( "[MobileModLoader] OggVorbis redirect: '%s' -> '%s'",
                       oggPath.c_str(), effectivePath.c_str() );
            return true;
        }
    }

    RadSourceStatus CreateRadSource( const std::shared_ptr< const VfsSnapshot >& snapshot,
                                     const std::string& path,
                                     MML_RadSource** outSource,
                                     unsigned int* outSize,
                                     std::string& error )
    {
        error.clear();
        if( outSource == NULL || outSize == NULL )
        {
            error = "null output";
            return RadSourceFailed;
        }
        *outSource = NULL;
        *outSize = 0;
        if( !snapshot )
        {
            return RadSourceNotHandled;
        }

        // Resolve first so a path that is not a mod stays silent and cheap.
        VfsFile file;
        if( !ResolveAny( snapshot, path, file ) )
        {
            return RadSourceNotHandled;
        }
        if( file.size > std::numeric_limits< unsigned int >::max() )
        {
            error = "file is too large for the RAD file API: " + path;
            return RadSourceFailed;
        }

        VfsFileHandle handle;
        if( !OpenAny( snapshot, path, handle, error ) )
        {
            return RadSourceFailed;
        }

        MML_RadSource* source = new ( std::nothrow ) MML_RadSource();
        if( source == NULL )
        {
            error = "out of memory";
            return RadSourceFailed;
        }
        source->handle = handle;
        *outSource = source;
        *outSize = static_cast< unsigned int >( file.size );
        return RadSourceCreated;
    }

    RadSourceStatus CreateRadSourceWithMods(
        const std::shared_ptr< const VfsSnapshot >& snapshot,
        const std::shared_ptr< const Lua::ModRedirectMap >& redirects,
        Lua::PathHandlerHost* handlers,
        const std::string& path,
        MML_RadSource** outSource,
        unsigned int* outSize,
        std::string& error,
        std::string* rewrittenPath )
    {
        error.clear();
        if( rewrittenPath != NULL )
        {
            rewrittenPath->clear();
        }
        if( outSource == NULL || outSize == NULL )
        {
            error = "null output";
            return RadSourceFailed;
        }
        *outSource = NULL;
        *outSize = 0;
        if( !snapshot )
        {
            return RadSourceNotHandled;
        }

        std::string effectivePath = path;
        std::string rewriteTarget;
        std::string generatedContent;
        bool hasGeneratedContent = false;

        if( redirects )
        {
            const Lua::RedirectResolution resolution =
                redirects->Resolve( path );
            std::string candidate;
            if( resolution.cyclic )
            {
                Log::Info( "[MobileModLoader] redirect cycle for '%s'; using original",
                           path.c_str() );
            }
            else if( resolution.type == Lua::RedirectResolution::Redirect )
            {
                candidate = resolution.target;
            }
            else if( resolution.type == Lua::RedirectResolution::Handler )
            {
                if( handlers == NULL )
                {
                    Log::Info( "[MobileModLoader] no handler host for '%s'",
                               path.c_str() );
                }
                else if( s_HandlerDepth > 0 )
                {
                    Log::Info( "[MobileModLoader] reentrant path handler for '%s' skipped",
                               path.c_str() );
                }
                else
                {
                    std::string redirectedPath;
                    std::string handlerOutput;
                    std::string handlerError;
                    bool handlerHasOutput = false;
                    ++s_HandlerDepth;
                    const std::string handlerPath =
                        CanonicalHandlerPath( snapshot, path );
                    const bool ok = handlers->Run(
                        snapshot, resolution.modFileName, resolution.target,
                        handlerPath, redirectedPath, handlerError,
                        &handlerOutput, &handlerHasOutput );
                    --s_HandlerDepth;

                    if( !ok )
                    {
                        Log::Error( "[MobileModLoader] path handler '%s' failed for "
                                    "'%s': %s", resolution.target.c_str(),
                                    path.c_str(), handlerError.c_str() );
                    }
                    else if( !redirectedPath.empty() )
                    {
                        candidate = redirectedPath;
                    }
                    else if( handlerHasOutput )
                    {
                        generatedContent = handlerOutput;
                        hasGeneratedContent = true;
                        Log::Info( "[MobileModLoader] path handler '%s' generated "
                                   "%u bytes for '%s'",
                                   resolution.modFileName.c_str(),
                                   static_cast< unsigned int >(
                                       generatedContent.size() ),
                                   path.c_str() );
                    }
                }
            }

            if( !candidate.empty() )
            {
                VfsFile target;
                if( ResolveAny( snapshot, candidate, target ) )
                {
                    effectivePath = candidate;
                }
                else
                {
                    // Not provided by a mod: it may be an original game file
                    // that RAD can open directly after a path rewrite.
                    std::string enginePath;
                    if( rewrittenPath != NULL &&
                        ToEnginePath( candidate, enginePath ) &&
                        !SamePath( enginePath, path ) )
                    {
                        *rewrittenPath = enginePath;
                        return RadSourceNotHandled;
                    }
                    Log::Info( "[MobileModLoader] redirect '%s' -> '%s' not served "
                               "by a mod; using original",
                               path.c_str(), candidate.c_str() );
                }
            }
        }

        if( !hasGeneratedContent &&
            TryOggVorbisRedirect( snapshot, effectivePath, generatedContent,
                                  error ) )
        {
            hasGeneratedContent = true;
        }

        if( hasGeneratedContent )
        {
            if( generatedContent.size() >
                std::numeric_limits< unsigned int >::max() )
            {
                error = "generated path handler output too large: " + path;
                return RadSourceFailed;
            }
            MML_RadSource* source = new ( std::nothrow ) MML_RadSource();
            if( source == NULL )
            {
                error = "out of memory";
                return RadSourceFailed;
            }
            source->hasGeneratedContent = true;
            source->generatedContent = generatedContent;
            *outSource = source;
            *outSize = static_cast< unsigned int >(
                source->generatedContent.size() );
            return RadSourceCreated;
        }

        VfsFile file;
        if( !ResolveAny( snapshot, effectivePath, file ) )
        {
            return RadSourceNotHandled;
        }

        if( file.size > std::numeric_limits< unsigned int >::max() )
        {
            error = "file is too large for the RAD file API: " + effectivePath;
            return RadSourceFailed;
        }

        VfsFileHandle handle;
        if( !OpenAny( snapshot, effectivePath, handle, error ) )
        {
            return RadSourceFailed;
        }

        MML_RadSource* source = new ( std::nothrow ) MML_RadSource();
        if( source == NULL )
        {
            error = "out of memory";
            return RadSourceFailed;
        }
        source->handle = handle;
        *outSource = source;
        *outSize = static_cast< unsigned int >( file.size );
        return RadSourceCreated;
    }

    void InstallRadSource()
    {
#if defined( __GNUC__ )
        if( radFileSetVfsSourceCallbacks != NULL )
        {
            radFileSetVfsSourceCallbacks( &MML_RadSourceCreate,
                                          &MML_RadSourceRead,
                                          &MML_RadSourceRelease );
            if( radFileSetVfsRawCallback != NULL )
            {
                radFileSetVfsRawCallback( &MML_RadSourceCreateRaw );
            }
            Log::Info( "[MobileModLoader] RAD direct LSPA reading installed" );
        }
        else
        {
            Log::Info( "[MobileModLoader] RAD direct LSPA reading unavailable "
                       "(radcore not linked)" );
        }
#endif
    }
}

int MML_RadSourceCreateRaw( const char* radPath,
                            MML_RadSource** outSource,
                            unsigned int* outSize )
{
    if( radPath == NULL || outSource == NULL || outSize == NULL )
    {
        return -1;
    }
    *outSource = NULL;
    *outSize = 0;
    MobileModLoader::ModContentRegistry& registry =
        MobileModLoader::ModContentRegistry::GetInstance();
    const std::shared_ptr< const MobileModLoader::VfsSnapshot > snapshot =
        registry.GetSnapshot();
    std::string error;
    const MobileModLoader::RadSourceStatus status =
        MobileModLoader::CreateRadSource( snapshot, std::string( radPath ),
                                          outSource, outSize, error );
    if( status == MobileModLoader::RadSourceFailed )
    {
        MobileModLoader::Log::Error(
            "[MobileModLoader] raw VFS source failed for '%s': %s",
            radPath, error.c_str() );
        return -1;
    }
    return status == MobileModLoader::RadSourceCreated ? 1 : 0;
}

int MML_RadSourceCreate( const char* radPath,
                         const char* driveName,
                         MML_RadSource** outSource,
                         unsigned int* outSize,
                         char* rewrittenPath,
                         unsigned int rewrittenCapacity )
{
    (void)driveName; // Android mounts a single root; kept for future drives.

    if( radPath == NULL || outSource == NULL || outSize == NULL )
    {
        return -1;
    }
    if( rewrittenPath != NULL && rewrittenCapacity > 0 )
    {
        rewrittenPath[ 0 ] = '\0';
    }

    // Sound resources are locked down to RAD's 32-bit path keys and opened as
    // "0x<hash>" strings. Map the key back to the original game path so mod
    // audio overrides, redirects and format conversions are consulted too.
    std::string resolvedPath;
    const std::string requestedPath( radPath );
    if( MobileModLoader::ResolveRadSoundPath( requestedPath, resolvedPath ) )
    {
        radPath = resolvedPath.c_str();
    }

    static MobileModLoader::Lua::DefaultLuaDiagnostics diagnostics;
    static const std::shared_ptr< MobileModLoader::BaseGameFileSystem > baseFiles =
        MobileModLoader::CreateDefaultBaseGameFileSystem();
    static MobileModLoader::Lua::PathHandlerHost handlerHost(
        &diagnostics, MobileModLoader::kRadHandlerInstructionLimit, baseFiles );

    MobileModLoader::ModContentRegistry& registry =
        MobileModLoader::ModContentRegistry::GetInstance();
    const std::shared_ptr< const MobileModLoader::VfsSnapshot > snapshot =
        registry.GetSnapshot();
    const std::shared_ptr< const MobileModLoader::Lua::ModRedirectMap > redirects =
        registry.GetRedirectMap();

    std::string error;
    std::string rewritten;
    const MobileModLoader::RadSourceStatus status =
        MobileModLoader::CreateRadSourceWithMods(
            snapshot, redirects, snapshot ? &handlerHost : NULL,
            radPath, outSource, outSize, error, &rewritten );

    if( status == MobileModLoader::RadSourceFailed )
    {
        MobileModLoader::Log::Error( "[MobileModLoader] RAD source failed for '%s': %s",
                                     radPath, error.c_str() );
        return -1;
    }
    if( !rewritten.empty() && rewrittenPath != NULL && rewrittenCapacity > 0 )
    {
        if( rewritten.size() + 1 > rewrittenCapacity )
        {
            MobileModLoader::Log::Error(
                "[MobileModLoader] redirected path too long for RAD: '%s'",
                rewritten.c_str() );
            return 0;
        }
        std::memcpy( rewrittenPath, rewritten.c_str(), rewritten.size() + 1 );
        return 2;
    }
    return status == MobileModLoader::RadSourceCreated ? 1 : 0;
}

bool MML_RadSourceRead( MML_RadSource* source,
                        unsigned int position,
                        void* buffer,
                        unsigned int bytesToRead )
{
    if( source == NULL )
    {
        return false;
    }
    if( bytesToRead == 0 )
    {
        return true;
    }
    if( buffer == NULL )
    {
        return false;
    }

    const unsigned long long sourceSize = source->hasGeneratedContent
        ? static_cast< unsigned long long >( source->generatedContent.size() )
        : static_cast< unsigned long long >(
              source->handle.GetFile().size );
    unsigned int realBytes = 0;
    if( position < sourceSize )
    {
        const unsigned long long available = sourceSize - position;
        realBytes = available < bytesToRead
            ? static_cast< unsigned int >( available )
            : bytesToRead;
    }

    if( realBytes > 0 )
    {
        if( source->hasGeneratedContent )
        {
            std::memcpy( buffer,
                         source->generatedContent.data() + position,
                         realBytes );
        }
        else
        {
            std::string error;
            if( !source->handle.ReadRange( position, buffer, realBytes, error ) )
            {
                MobileModLoader::Log::Error(
                    "[MobileModLoader] RAD source read failed: %s",
                    error.c_str() );
                return false;
            }
        }
    }

    // RAD caps reads to the sector-rounded file size and asserts that the
    // whole request was served, so the tail past EOF must be zeroed.
    if( realBytes < bytesToRead )
    {
        std::memset( static_cast< unsigned char* >( buffer ) + realBytes, 0,
                     bytesToRead - realBytes );
    }
    return true;
}

void MML_RadSourceRelease( MML_RadSource* source )
{
    delete source;
}
