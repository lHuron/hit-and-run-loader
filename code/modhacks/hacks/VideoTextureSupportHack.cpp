#include <modhacks/hacks/VideoTextureSupportHack.h>

#include <modhacks/hacks/ModFfmpegCodec.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>
#include <modhacks/ModHack.h>

#include <p3d/texture.hpp>
#include <p3d/utility.hpp>
#include <pddi/pddi.hpp>

#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace
{
    // Hybrid playback limits. Small clips are decoded once into RAM; larger
    // clips stream through a background worker. Everything else falls back to
    // a static first-frame texture.
    const int kMaxPredecodedDimension = 256;
    const int kMaxPredecodedFrames = 128;
    const std::size_t kMaxPredecodedClipBytes = 2u * 1024u * 1024u;
    const std::size_t kMaxPredecodedTotalBytes = 8u * 1024u * 1024u;
    const int kMaxStreamingVideos = 4;
    const std::chrono::milliseconds kStreamingInactivityTimeout( 500 );
    const std::chrono::milliseconds kStreamingInactivityPoll( 100 );

    bool IsPowerOfTwo( int value )
    {
        return value > 0 && ( value & ( value - 1 ) ) == 0;
    }

    void UploadTopDownRgba( tTexture* texture, int width, int height,
                            const unsigned char* rgba, std::size_t rgbaSize )
    {
        if( texture == NULL || width <= 0 || height <= 0 ||
            rgba == NULL ||
            rgbaSize < static_cast< std::size_t >( width ) *
                           static_cast< std::size_t >( height ) * 4u )
        {
            return;
        }
        pddiLockInfo* lock = texture->Lock( 0 );
        if( lock == NULL )
        {
            return;
        }
        if( lock->bits != NULL &&
            lock->width == width && lock->height == height )
        {
            unsigned char* base = static_cast< unsigned char* >( lock->bits );
            const std::size_t rowBytes = static_cast< std::size_t >( width ) * 4u;
            for( int row = 0; row < height; ++row )
            {
                unsigned char* destination =
                    base + static_cast< std::ptrdiff_t >( row ) * lock->pitch;
                const unsigned char* source =
                    rgba + static_cast< std::size_t >( row ) * rowBytes;
                if( lock->native )
                {
                    // PDDI native 32-bit pixels are stored as B,G,R,A bytes.
                    for( int x = 0; x < width; ++x )
                    {
                        destination[ x * 4 + 0 ] = source[ x * 4 + 2 ];
                        destination[ x * 4 + 1 ] = source[ x * 4 + 1 ];
                        destination[ x * 4 + 2 ] = source[ x * 4 + 0 ];
                        destination[ x * 4 + 3 ] = source[ x * 4 + 3 ];
                    }
                }
                else
                {
                    std::memcpy( destination, source, rowBytes );
                }
            }
        }
        // Always unlock the texture, including size mismatches or null bits.
        texture->Unlock( 0 );
    }

    struct VideoEntry
    {
        VideoEntry()
            : texture( NULL ), predecoded( false ), streaming( false ),
              width( 0 ), height( 0 ), fps( 30.0 ), frameCount( 0 ),
              elapsedSeconds( 0.0 ), uploadedFrame( 0 ), cachedBytes( 0 ),
              decoder( NULL ), stop( false ), paused( false ),
              pendingIndex( 0 ), pendingReady( false ), uploadedIndex( 0 )
        {
        }

        std::string nameLower;
        tTexture* texture;

        bool predecoded;
        bool streaming;
        int width;
        int height;
        double fps;
        int frameCount;
        std::vector< unsigned char > allFrames;
        double elapsedSeconds;
        int uploadedFrame;
        std::size_t cachedBytes;
        ModFfmpeg::VideoDecoder* decoder;

        std::thread worker;
        std::mutex mutex;
        std::condition_variable condition;
        bool stop;
        bool paused;
        std::vector< unsigned char > pendingFrame;
        int pendingIndex;
        bool pendingReady;
        int uploadedIndex;
        std::chrono::steady_clock::time_point lastMainPulse;
    };

    struct VideoManager
    {
        VideoManager()
            : cachedBytes( 0 ), streamingCount( 0 ),
              revision( ~0ull ), initialized( false )
        {
        }

        std::mutex mutex;
        std::map< tTexture*, VideoEntry* > byTexture;
        std::size_t cachedBytes;
        int streamingCount;
        unsigned long long revision;
        bool initialized;
    };

    VideoManager* GetVideoManager()
    {
        // Intentionally never deleted: tTexture destructors may run during
        // engine shutdown after static destructors would have executed.
        static VideoManager* manager = NULL;
        static std::once_flag once;
        std::call_once( once, []() { manager = new VideoManager(); } );
        return manager;
    }

    void PrepareEntryForDelete( VideoEntry* entry )
    {
        if( entry == NULL )
        {
            return;
        }
        if( entry->streaming )
        {
            {
                std::lock_guard< std::mutex > lock( entry->mutex );
                entry->stop = true;
                entry->condition.notify_all();
            }
            if( entry->worker.joinable() )
            {
                entry->worker.join();
            }
        }
        delete entry->decoder;
        entry->decoder = NULL;
    }

    void DeleteEntry( VideoEntry* entry )
    {
        if( entry == NULL )
        {
            return;
        }
        PrepareEntryForDelete( entry );
        delete entry;
    }

    void ForgetEntryLocked( VideoManager* manager, VideoEntry* entry )
    {
        manager->byTexture.erase( entry->texture );
        if( entry->cachedBytes <= manager->cachedBytes )
        {
            manager->cachedBytes -= entry->cachedBytes;
        }
        else
        {
            manager->cachedBytes = 0;
        }
        if( entry->streaming && manager->streamingCount > 0 )
        {
            --manager->streamingCount;
        }
    }

    void RemoveAllEntriesLocked( VideoManager* manager )
    {
        // Detach every entry before deleting it. Workers never take the
        // manager lock, so stopping and joining them here is deadlock-free.
        std::vector< VideoEntry* > entries;
        entries.reserve( manager->byTexture.size() );
        for( std::map< tTexture*, VideoEntry* >::iterator it =
                 manager->byTexture.begin();
             it != manager->byTexture.end(); ++it )
        {
            entries.push_back( it->second );
        }
        manager->byTexture.clear();
        manager->cachedBytes = 0;
        manager->streamingCount = 0;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            DeleteEntry( entries[ i ] );
        }
    }

    void SynchronizeRevisionLocked( VideoManager* manager )
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( manager->initialized && manager->revision != revision )
        {
            RemoveAllEntriesLocked( manager );
        }
        manager->revision = revision;
        manager->initialized = true;
    }

    void ReleaseReservation( VideoManager* manager, std::size_t cachedBytes,
                             bool streamingSlot )
    {
        if( cachedBytes == 0 && !streamingSlot )
        {
            return;
        }
        std::lock_guard< std::mutex > lock( manager->mutex );
        if( cachedBytes <= manager->cachedBytes )
        {
            manager->cachedBytes -= cachedBytes;
        }
        else
        {
            manager->cachedBytes = 0;
        }
        if( streamingSlot && manager->streamingCount > 0 )
        {
            --manager->streamingCount;
        }
    }

    void VideoWorkerMain( VideoEntry* entry )
    {
        if( entry == NULL || entry->decoder == NULL )
        {
            return;
        }
        const double fps = entry->fps > 0.1 ? entry->fps : 30.0;
        long long intervalMicros =
            static_cast< long long >( 1000000.0 / fps );
        if( intervalMicros < 1000 )
        {
            intervalMicros = 1000;
        }
        const std::chrono::microseconds interval( intervalMicros );
        std::chrono::steady_clock::time_point nextDue =
            std::chrono::steady_clock::now();
        if( !entry->decoder->Rewind() )
        {
            return;
        }

        std::vector< unsigned char > frame;
        int frameIndex = 0;
        int consecutiveEmpty = 0;
        for( ;; )
        {
            {
                std::unique_lock< std::mutex > lock( entry->mutex );
                if( entry->stop )
                {
                    break;
                }
                while( entry->paused && !entry->stop )
                {
                    entry->condition.wait( lock );
                    nextDue = std::chrono::steady_clock::now();
                }
                if( entry->stop )
                {
                    break;
                }

                const std::chrono::steady_clock::time_point now =
                    std::chrono::steady_clock::now();
                if( now - entry->lastMainPulse > kStreamingInactivityTimeout )
                {
                    // The game loop is paused/backgrounded or stalled. Stop
                    // decoding until main-thread updates resume.
                    entry->condition.wait_for( lock,
                                               kStreamingInactivityPoll );
                    nextDue = std::chrono::steady_clock::now();
                    continue;
                }
                if( nextDue > now )
                {
                    entry->condition.wait_until(
                        lock, nextDue,
                        [ entry ]()
                        {
                            return entry->stop || entry->paused;
                        } );
                    if( entry->stop )
                    {
                        break;
                    }
                    if( entry->paused )
                    {
                        nextDue = std::chrono::steady_clock::now();
                        continue;
                    }
                }
                if( std::chrono::steady_clock::now() - entry->lastMainPulse >
                    kStreamingInactivityTimeout )
                {
                    nextDue = std::chrono::steady_clock::now();
                    continue;
                }
            }

            if( !entry->decoder->DecodeNextFrame( frame ) )
            {
                ++consecutiveEmpty;
                if( consecutiveEmpty >= 2 || !entry->decoder->Rewind() )
                {
                    break;
                }
                frameIndex = 0;
                continue;
            }
            consecutiveEmpty = 0;

            {
                std::lock_guard< std::mutex > lock( entry->mutex );
                if( entry->stop )
                {
                    break;
                }
                if( !entry->paused )
                {
                    entry->pendingFrame.swap( frame );
                    entry->pendingIndex = frameIndex;
                    entry->pendingReady = true;
                }
            }
            ++frameIndex;
            nextDue += interval;
            const std::chrono::steady_clock::time_point now =
                std::chrono::steady_clock::now();
            // If the game/CPU stalled, catch the stream clock up to real time
            // instead of spinning through a long backlog of missed frames.
            if( nextDue + interval * 2 < now )
            {
                nextDue = now;
            }
        }
    }
}

tTexture* VideoTextureSupportHack::CreateVideoTexture( const char* textureName,
                                                        tEntityStore* store )
{
    if( textureName == NULL || textureName[ 0 ] == '\0' || store == NULL ||
        !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::VideoTextureSupport ) )
    {
        return NULL;
    }
    const std::string name = textureName;
    const std::string lower = ModHack::ToLower( name );
    if( lower.size() < 4 ||
        lower.compare( lower.size() - 4, 4, ".rmv" ) != 0 )
    {
        return NULL;
    }

    VideoManager* manager = GetVideoManager();
    {
        std::lock_guard< std::mutex > lock( manager->mutex );
        SynchronizeRevisionLocked( manager );
    }

    std::vector< unsigned char > bytes;
    if( !MobileModLoader::ReadModFileBytes( name, bytes ) ||
        bytes.empty() )
    {
        return NULL;
    }

    ModFfmpeg::VideoDecoder* decoder = new ModFfmpeg::VideoDecoder();
    if( !decoder->Open( &bytes[ 0 ], bytes.size() ) )
    {
        delete decoder;
        return NULL;
    }
    // The decoder keeps its own copy of the stream; release the duplicate
    // buffer before any per-frame allocations happen.
    std::vector< unsigned char >().swap( bytes );

    int width = decoder->GetWidth();
    int height = decoder->GetHeight();
    double fps = decoder->GetFrameRate();
    int frameCount = decoder->GetFrameCount();
    if( width <= 0 || height <= 0 )
    {
        delete decoder;
        return NULL;
    }
    if( fps < 0.1 || fps > 240.0 )
    {
        fps = 30.0;
    }

    bool predecoded = false;
    std::vector< unsigned char > allFrames;
    std::size_t reservedCachedBytes = 0;
    int estimatedFrames = frameCount;
    if( estimatedFrames <= 0 && decoder->GetDurationSeconds() > 0.0 )
    {
        estimatedFrames = static_cast< int >(
            decoder->GetDurationSeconds() * fps + 0.5 );
    }
    const std::size_t initialFrameBytes =
        static_cast< std::size_t >( width ) *
        static_cast< std::size_t >( height ) * 4u;
    const bool smallClip =
        IsPowerOfTwo( width ) && IsPowerOfTwo( height ) &&
        width <= kMaxPredecodedDimension &&
        height <= kMaxPredecodedDimension &&
        estimatedFrames > 0 &&
        estimatedFrames <= kMaxPredecodedFrames &&
        initialFrameBytes <= kMaxPredecodedClipBytes &&
        initialFrameBytes * static_cast< std::size_t >( estimatedFrames ) <=
            kMaxPredecodedClipBytes;
    if( smallClip )
    {
        std::vector< unsigned char > candidate;
        if( decoder->DecodeAllFrames( candidate, kMaxPredecodedClipBytes ) )
        {
            const int decodedWidth = decoder->GetWidth();
            const int decodedHeight = decoder->GetHeight();
            const std::size_t decodedFrameBytes =
                static_cast< std::size_t >( decodedWidth ) *
                static_cast< std::size_t >( decodedHeight ) * 4u;
            if( decodedWidth > 0 && decodedHeight > 0 &&
                IsPowerOfTwo( decodedWidth ) &&
                IsPowerOfTwo( decodedHeight ) &&
                decodedFrameBytes > 0 &&
                candidate.size() % decodedFrameBytes == 0 )
            {
                width = decodedWidth;
                height = decodedHeight;
                std::lock_guard< std::mutex > lock( manager->mutex );
                if( manager->cachedBytes <= kMaxPredecodedTotalBytes &&
                    candidate.size() <=
                        kMaxPredecodedTotalBytes - manager->cachedBytes )
                {
                    reservedCachedBytes = candidate.size();
                    manager->cachedBytes += reservedCachedBytes;
                    allFrames.swap( candidate );
                    frameCount = static_cast< int >(
                        allFrames.size() / decodedFrameBytes );
                    predecoded = frameCount > 0;
                    if( !predecoded )
                    {
                        manager->cachedBytes -= reservedCachedBytes;
                        reservedCachedBytes = 0;
                        allFrames.clear();
                    }
                }
            }
        }
    }

    std::vector< unsigned char > firstFrame;
    const unsigned char* firstFrameData = NULL;
    std::size_t firstFrameBytes = 0;
    if( predecoded )
    {
        firstFrameBytes = static_cast< std::size_t >( width ) *
                          static_cast< std::size_t >( height ) * 4u;
        firstFrameData = &allFrames[ 0 ];
    }
    else
    {
        if( decoder->Rewind() && decoder->DecodeNextFrame( firstFrame ) )
        {
            width = decoder->GetWidth();
            height = decoder->GetHeight();
            if( !firstFrame.empty() )
            {
                firstFrameData = &firstFrame[ 0 ];
                firstFrameBytes = firstFrame.size();
            }
        }
        else
        {
            ReleaseReservation( manager, reservedCachedBytes, false );
            delete decoder;
            return NULL;
        }
    }

    const std::size_t frameBytes =
        static_cast< std::size_t >( width ) *
        static_cast< std::size_t >( height ) * 4u;
    const bool powerOfTwo =
        IsPowerOfTwo( width ) && IsPowerOfTwo( height );
    if( width <= 0 || height <= 0 || frameBytes == 0 ||
        firstFrameData == NULL || firstFrameBytes < frameBytes )
    {
        ReleaseReservation( manager, reservedCachedBytes, false );
        delete decoder;
        return NULL;
    }

    bool streamingSlot = false;
    if( !predecoded && powerOfTwo )
    {
        std::lock_guard< std::mutex > lock( manager->mutex );
        if( manager->streamingCount < kMaxStreamingVideos )
        {
            ++manager->streamingCount;
            streamingSlot = true;
        }
    }

    tTexture* texture = new tTexture();
    const pddiTextureUsageHint usage =
        ( predecoded || streamingSlot ) ? PDDI_USAGE_DYNAMIC
                                        : PDDI_USAGE_STATIC;
    if( !texture->Create( width, height, 32, 8, 0, PDDI_TEXTYPE_RGB,
                          usage ) ||
        texture->GetTexture() == NULL )
    {
        ReleaseReservation( manager, reservedCachedBytes, streamingSlot );
        texture->Release();
        delete decoder;
        return NULL;
    }
    UploadTopDownRgba( texture, width, height, firstFrameData, firstFrameBytes );
    texture->SetName( textureName );

    // Store the texture in the private temporary store of this load request.
    // The load worker thread must not mutate the shared global inventory;
    // when the request completes, the store is dumped into the destination
    // section (for example FE_RewardsScreen) and follows its lifetime.
    store->Store( texture );
    // radLoadObject instances start with refcount 0; Store() takes the first
    // reference. Do not Release() here: that would destroy the texture while
    // the temporary load store (and the shader that references it) still uses
    // it. tTexture destruction invokes OnTextureDestroyed so decoders/workers
    // are released with it.

    if( !predecoded && !streamingSlot )
    {
        delete decoder;
        return texture;
    }

    VideoEntry* entry = new VideoEntry();
    entry->nameLower = lower;
    entry->texture = texture;
    entry->predecoded = predecoded;
    entry->streaming = streamingSlot;
    entry->width = width;
    entry->height = height;
    entry->fps = fps;
    entry->frameCount = frameCount;
    entry->elapsedSeconds = 0.0;
    entry->uploadedFrame = 0;
    entry->uploadedIndex = 0;
    if( predecoded )
    {
        entry->allFrames.swap( allFrames );
        entry->cachedBytes = reservedCachedBytes;
        delete decoder;
        decoder = NULL;
    }
    else
    {
        entry->decoder = decoder;
        decoder = NULL;
        entry->lastMainPulse = std::chrono::steady_clock::now();
    }

    if( streamingSlot )
    {
        entry->worker = std::thread( &VideoWorkerMain, entry );
    }

    {
        std::lock_guard< std::mutex > lock( manager->mutex );
        manager->byTexture[ texture ] = entry;
    }
    return texture;
}

void VideoTextureSupportHack::Update( unsigned int elapsedMs, bool paused )
{
    VideoManager* manager = GetVideoManager();
    std::lock_guard< std::mutex > lock( manager->mutex );
    if( !manager->initialized )
    {
        return;
    }
    SynchronizeRevisionLocked( manager );
    if( manager->byTexture.empty() )
    {
        return;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::VideoTextureSupport ) )
    {
        RemoveAllEntriesLocked( manager );
        return;
    }

    const std::chrono::steady_clock::time_point now =
        std::chrono::steady_clock::now();
    const double elapsedSeconds =
        static_cast< double >( elapsedMs ) * 0.001;
    for( std::map< tTexture*, VideoEntry* >::iterator it =
              manager->byTexture.begin();
         it != manager->byTexture.end(); ++it )
    {
        VideoEntry* entry = it->second;
        if( entry == NULL || entry->texture == NULL )
        {
            continue;
        }
        if( entry->predecoded )
        {
            if( paused || entry->frameCount <= 1 )
            {
                continue;
            }
            entry->elapsedSeconds += elapsedSeconds;
            const double totalFramesTime =
                static_cast< double >( entry->frameCount ) / entry->fps;
            if( totalFramesTime > 0.0 )
            {
                entry->elapsedSeconds = std::fmod( entry->elapsedSeconds,
                                                   totalFramesTime );
            }
            int frameIndex = static_cast< int >(
                entry->elapsedSeconds * entry->fps );
            if( frameIndex < 0 )
            {
                frameIndex = 0;
            }
            frameIndex %= entry->frameCount;
            if( frameIndex != entry->uploadedFrame )
            {
                const std::size_t frameBytes =
                    static_cast< std::size_t >( entry->width ) *
                    static_cast< std::size_t >( entry->height ) * 4u;
                const std::size_t offset =
                    static_cast< std::size_t >( frameIndex ) * frameBytes;
                if( offset + frameBytes <= entry->allFrames.size() )
                {
                    UploadTopDownRgba( entry->texture, entry->width,
                                       entry->height,
                                       &entry->allFrames[ offset ],
                                       frameBytes );
                    entry->uploadedFrame = frameIndex;
                }
            }
            continue;
        }

        if( entry->streaming )
        {
            std::vector< unsigned char > frame;
            int frameIndex = entry->uploadedIndex;
            bool upload = false;
            {
                std::lock_guard< std::mutex > entryLock( entry->mutex );
                const bool stale =
                    now - entry->lastMainPulse > kStreamingInactivityTimeout;
                const bool pauseChanged = ( entry->paused != paused );
                entry->lastMainPulse = now;
                if( pauseChanged )
                {
                    entry->paused = paused;
                }
                if( !paused && entry->pendingReady )
                {
                    frame.swap( entry->pendingFrame );
                    frameIndex = entry->pendingIndex;
                    entry->pendingReady = false;
                    upload = ( frameIndex != entry->uploadedIndex );
                }
                if( stale || pauseChanged )
                {
                    entry->condition.notify_all();
                }
            }
            if( upload && !frame.empty() )
            {
                const std::size_t frameBytes =
                    static_cast< std::size_t >( entry->width ) *
                    static_cast< std::size_t >( entry->height ) * 4u;
                if( frame.size() >= frameBytes )
                {
                    UploadTopDownRgba( entry->texture, entry->width,
                                       entry->height, &frame[ 0 ],
                                       frameBytes );
                    entry->uploadedIndex = frameIndex;
                }
            }
        }
    }
}

void VideoTextureSupportHack::OnTextureDestroyed( tTexture* texture )
{
    if( texture == NULL )
    {
        return;
    }
    VideoManager* manager = GetVideoManager();
    VideoEntry* entry = NULL;
    {
        std::lock_guard< std::mutex > lock( manager->mutex );
        std::map< tTexture*, VideoEntry* >::iterator it =
            manager->byTexture.find( texture );
        if( it == manager->byTexture.end() )
        {
            return;
        }
        entry = it->second;
        ForgetEntryLocked( manager, entry );
    }
    // Tear down the worker outside the manager lock.
    DeleteEntry( entry );
}
