// Host tests for VideoTextureSupportHack playback/lifecycle. Uses mock P3D
// texture/inventory types and the deterministic fake decoder in
// tests/mock_video so no game, FFmpeg, RAD or Android code is required.
// The real FFmpeg Bink decoder is exercised separately by
// test_video_decoder.cpp when FFmpeg libraries are available.

#include "MobileModLoader.h"
#include "ModHackIds.h"
#include "modhacks/hacks/ModFfmpegCodec.h"
#include "modhacks/hacks/VideoTextureSupportHack.h"
#include "p3d/texture.hpp"
#include "p3d/utility.hpp"
#include "pddi/pddi.hpp"

#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

namespace p3d
{
    MockInventoryStore* inventory = NULL;
}

namespace
{
    int gChecks = 0;
    int gFailures = 0;

    void Check( bool condition, const char* expression, int line )
    {
        ++gChecks;
        if( !condition )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s\n", line, expression );
        }
    }

#define CHECK( expr ) Check( ( expr ), #expr, __LINE__ )

    void SleepMs( int milliseconds )
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds( milliseconds ) );
    }

    void AddVideo( const char* path, int width, int height, int frames,
                   double fps, int id )
    {
        MockVideo::State().files[ path ] =
            MockVideo::MakeFakeVideo( width, height, frames, fps, id );
    }

    void InstallHooks()
    {
        tSetTextureDestroyedCallback(
            &VideoTextureSupportHack::OnTextureDestroyed );
    }

    bool Pixel0Is( tTexture* texture, unsigned char value )
    {
        return texture != NULL && texture->Pixel( 0 ) == value;
    }
}

int main()
{
    MockInventoryStore inventory;
    p3d::inventory = &inventory;
    InstallHooks();
    MockVideo::State().revision = 1;
    MockVideo::State().enabled = true;

    // Missing/invalid requests and the hack gate.
    MockVideo::State().enabled = false;
    AddVideo( "/GameData/disabled.rmv", 32, 32, 4, 20.0, 1 );
    CHECK( VideoTextureSupportHack::CreateVideoTexture( "/GameData/disabled.rmv", &inventory ) == NULL );
    MockVideo::State().enabled = true;
    CHECK( VideoTextureSupportHack::CreateVideoTexture( "/GameData/disabled.rmv", &inventory ) != NULL );
    CHECK( VideoTextureSupportHack::CreateVideoTexture( "/GameData/not_video.png", &inventory ) == NULL );
    CHECK( VideoTextureSupportHack::CreateVideoTexture( "/GameData/missing.rmv", &inventory ) == NULL );
    inventory.RemoveAll();
    MockVideo::State().files.clear();
    MockVideo::State().revision++;

    // Small clip: fully predecoded, animated on the main thread, looped and
    // owned by the load store.
    AddVideo( "/GameData/small.rmv", 32, 32, 4, 20.0, 7 );
    tTexture* small = VideoTextureSupportHack::CreateVideoTexture( "/GameData/small.rmv", &inventory );
    CHECK( small != NULL );
    CHECK( small->IsDynamic() );
    CHECK( small->GetName() == "/GameData/small.rmv" );
    CHECK( small->PixelCount() == 32u * 32u * 4u );
    CHECK( Pixel0Is( small, 1 ) && small->Pixel( 1 ) == 7 );
    CHECK( inventory.Find( "/GameData/small.rmv" ) == small );
    // Newly allocated radLoadObjects start at refcount 0; the load store must
    // own exactly the single reference after CreateVideoTexture returns.
    CHECK( small->GetRefCount() == 1 );

    MockInventoryStore otherStore;
    tTexture* otherSmall = VideoTextureSupportHack::CreateVideoTexture(
        "/GameData/small.rmv", &otherStore );
    CHECK( otherSmall != NULL && otherSmall != small );
    CHECK( otherStore.Find( "/GameData/small.rmv" ) == otherSmall );
    CHECK( otherSmall->GetRefCount() == 1 );
    otherStore.RemoveAll();

    // Simulate the loader's temporary-store Dump into the destination
    // inventory section (AddRef in the section, then temp store released):
    // the texture survives until the destination section is unloaded.
    MockInventoryStore tempStore;
    MockInventoryStore sectionStore;
    tTexture* transferred = VideoTextureSupportHack::CreateVideoTexture(
        "/GameData/small.rmv", &tempStore );
    CHECK( transferred != NULL );
    CHECK( tempStore.Find( "/GameData/small.rmv" ) == transferred );
    CHECK( transferred->GetRefCount() == 1 );
    sectionStore.Store( transferred );
    CHECK( transferred->GetRefCount() == 2 );
    tempStore.RemoveAll();
    CHECK( transferred->GetRefCount() == 1 );
    CHECK( sectionStore.Find( "/GameData/small.rmv" ) == transferred );
    CHECK( transferred->IsDynamic() );
    sectionStore.RemoveAll();

    VideoTextureSupportHack::Update( 0, false );
    CHECK( Pixel0Is( small, 1 ) );
    VideoTextureSupportHack::Update( 60, false ); // 1.2 frames -> frame 1
    CHECK( Pixel0Is( small, 2 ) && small->Pixel( 1 ) == 7 );
    VideoTextureSupportHack::Update( 40, false ); // 2.0 -> frame 2
    CHECK( Pixel0Is( small, 3 ) );
    VideoTextureSupportHack::Update( 100, false ); // 4.0 wraps -> frame 0
    CHECK( Pixel0Is( small, 1 ) );
    VideoTextureSupportHack::Update( 300, true ); // paused: no advance
    CHECK( Pixel0Is( small, 1 ) );
    VideoTextureSupportHack::Update( 60, false ); // resumed -> frame 1
    CHECK( Pixel0Is( small, 2 ) );

    // Content revision change drops active playback; the stored texture stays
    // usable as a frozen frame until its inventory section is released.
    const unsigned char frozen = small->Pixel( 0 );
    MockVideo::State().revision++;
    VideoTextureSupportHack::Update( 60, false );
    CHECK( small->Pixel( 0 ) == frozen );
    VideoTextureSupportHack::Update( 300, false );
    CHECK( small->Pixel( 0 ) == frozen );
    inventory.RemoveAll();
    MockVideo::State().files.clear();
    MockVideo::State().revision++;

    // Disabling the hack stops/clears playback, and re-enabling does not
    // resurrect the old entries.
    AddVideo( "/GameData/gate.rmv", 32, 32, 4, 20.0, 9 );
    tTexture* gated = VideoTextureSupportHack::CreateVideoTexture( "/GameData/gate.rmv", &inventory );
    CHECK( gated != NULL );
    VideoTextureSupportHack::Update( 60, false );
    CHECK( Pixel0Is( gated, 2 ) );
    MockVideo::State().enabled = false;
    VideoTextureSupportHack::Update( 60, false );
    CHECK( Pixel0Is( gated, 2 ) );
    VideoTextureSupportHack::Update( 200, false );
    CHECK( Pixel0Is( gated, 2 ) );
    MockVideo::State().enabled = true;
    VideoTextureSupportHack::Update( 200, false );
    CHECK( Pixel0Is( gated, 2 ) );
    inventory.RemoveAll();
    MockVideo::State().files.clear();
    MockVideo::State().revision++;

    // Non power-of-two dimensions are rejected like normal P3D/GLES2 textures.
    AddVideo( "/GameData/bad_size.rmv", 30, 30, 4, 20.0, 5 );
    CHECK( VideoTextureSupportHack::CreateVideoTexture( "/GameData/bad_size.rmv", &inventory ) == NULL );
    CHECK( inventory.Count() == 0 );
    MockVideo::State().files.clear();
    MockVideo::State().revision++;

    // Larger clips stream on workers. At most four are active; the fifth
    // falls back to a static first frame. Destroying one texture frees a slot.
    AddVideo( "/GameData/stream_a.rmv", 512, 256, 8, 50.0, 11 );
    AddVideo( "/GameData/stream_b.rmv", 512, 256, 8, 50.0, 12 );
    AddVideo( "/GameData/stream_c.rmv", 512, 256, 8, 50.0, 13 );
    AddVideo( "/GameData/stream_d.rmv", 512, 256, 8, 50.0, 14 );
    AddVideo( "/GameData/stream_e.rmv", 512, 256, 8, 50.0, 15 );
    AddVideo( "/GameData/stream_f.rmv", 512, 256, 8, 50.0, 16 );

    tTexture* streamA = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_a.rmv", &inventory );
    tTexture* streamB = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_b.rmv", &inventory );
    tTexture* streamC = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_c.rmv", &inventory );
    tTexture* streamD = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_d.rmv", &inventory );
    tTexture* streamE = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_e.rmv", &inventory );
    CHECK( streamA != NULL && streamA->IsDynamic() );
    CHECK( streamB != NULL && streamB->IsDynamic() );
    CHECK( streamC != NULL && streamC->IsDynamic() );
    CHECK( streamD != NULL && streamD->IsDynamic() );
    CHECK( streamE != NULL && !streamE->IsDynamic() );

    MockVideo::DecodeCalls().store( 0 );
    VideoTextureSupportHack::Update( 0, false );
    SleepMs( 80 );
    VideoTextureSupportHack::Update( 0, false );
    CHECK( streamA->Pixel( 0 ) >= 2 && streamA->Pixel( 0 ) <= 8 );
    CHECK( streamA->Pixel( 1 ) == 11 );

    // Pausing propagates to streaming workers and resuming restarts decoding.
    VideoTextureSupportHack::Update( 0, true );
    SleepMs( 40 );
    const unsigned long long pausedCalls = MockVideo::DecodeCalls().load();
    SleepMs( 160 );
    CHECK( MockVideo::DecodeCalls().load() == pausedCalls );
    VideoTextureSupportHack::Update( 0, false );
    const unsigned long long resumedCalls = MockVideo::DecodeCalls().load();
    SleepMs( 160 );
    CHECK( MockVideo::DecodeCalls().load() > resumedCalls );
    VideoTextureSupportHack::Update( 0, false );

    // Freeing a streaming texture releases its worker and slot.
    CHECK( inventory.Remove( "/GameData/stream_a.rmv" ) );
    tTexture* streamF = VideoTextureSupportHack::CreateVideoTexture( "/GameData/stream_f.rmv", &inventory );
    CHECK( streamF != NULL && streamF->IsDynamic() );

    // Unloading all textures must stop every remaining worker cleanly.
    inventory.RemoveAll();
    MockVideo::State().files.clear();
    MockVideo::State().revision++;
    VideoTextureSupportHack::Update( 0, false );
    CHECK( inventory.Count() == 0 );

    p3d::inventory = NULL;
    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
