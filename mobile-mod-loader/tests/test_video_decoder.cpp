// Host test for the real FFmpeg Bink VideoDecoder used by
// VideoTextureSupportHack. Built optionally by run_host_tests.sh when
// MML_FFMPEG_BUILD (an FFmpeg source/build tree with libraries) and
// MML_VIDEO_RMV (a .rmv Bink sample) are set.

#include "modhacks/hacks/ModFfmpegCodec.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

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
}

int main( int argc, char** argv )
{
    if( argc < 2 )
    {
        std::printf( "usage: test_video_decoder <sample.rmv>\n" );
        return 2;
    }
    std::ifstream file( argv[ 1 ], std::ios::binary );
    const std::vector< unsigned char > bytes(
        ( std::istreambuf_iterator< char >( file ) ),
        std::istreambuf_iterator< char >() );
    CHECK( !bytes.empty() );
    if( bytes.empty() )
    {
        return 1;
    }

    const unsigned char* data = &bytes[ 0 ];
    const std::size_t size = bytes.size();

    // Invalid inputs must fail cleanly and leave outputs empty.
    ModFfmpeg::VideoDecoder invalid;
    CHECK( !invalid.Open( NULL, 0 ) );
    static const unsigned char junk[] = "not a video stream";
    CHECK( !invalid.Open( junk, sizeof( junk ) - 1 ) );
    CHECK( !invalid.IsOpen() );
    std::vector< unsigned char > output;
    int legacyWidth = 7;
    int legacyHeight = 8;
    CHECK( !ModFfmpeg::DecodeFirstVideoFrameRgba(
        junk, sizeof( junk ) - 1, legacyWidth, legacyHeight, output ) );
    CHECK( legacyWidth == 0 && legacyHeight == 0 && output.empty() );

    ModFfmpeg::VideoDecoder decoder;
    CHECK( decoder.Open( data, size ) );
    CHECK( decoder.IsOpen() );
    const int width = decoder.GetWidth();
    const int height = decoder.GetHeight();
    const double fps = decoder.GetFrameRate();
    const int reportedFrames = decoder.GetFrameCount();
    CHECK( width > 0 && height > 0 );
    CHECK( fps > 0.1 && fps < 240.0 );
    CHECK( reportedFrames > 0 );
    CHECK( decoder.GetDurationSeconds() > 0.0 );

    std::vector< unsigned char > firstFrame;
    CHECK( decoder.DecodeNextFrame( firstFrame ) );
    const std::size_t frameBytes =
        static_cast< std::size_t >( width ) *
        static_cast< std::size_t >( height ) * 4u;
    CHECK( firstFrame.size() == frameBytes );

    int decodedFrames = 1;
    std::vector< unsigned char > frame;
    while( decoder.DecodeNextFrame( frame ) )
    {
        ++decodedFrames;
    }
    CHECK( decodedFrames == reportedFrames );
    CHECK( !decoder.DecodeNextFrame( frame ) );

    // Rewind must restart from frame 0 and produce identical pixels.
    CHECK( decoder.Rewind() );
    std::vector< unsigned char > firstAfterRewind;
    CHECK( decoder.DecodeNextFrame( firstAfterRewind ) );
    CHECK( firstAfterRewind == firstFrame );

    // Full predecode path respects the byte budget and yields all frames.
    std::vector< unsigned char > allFrames;
    const std::size_t totalBytes =
        frameBytes * static_cast< std::size_t >( decodedFrames );
    if( totalBytes <= 2u * 1024u * 1024u )
    {
        CHECK( decoder.DecodeAllFrames( allFrames, 2u * 1024u * 1024u ) );
        CHECK( allFrames.size() == totalBytes );
        CHECK( allFrames.size() >= firstFrame.size() &&
               std::memcmp( &allFrames[ 0 ], &firstFrame[ 0 ],
                            firstFrame.size() ) == 0 );
    }
    std::vector< unsigned char > tooSmall( 123, 0x5a );
    CHECK( !decoder.DecodeAllFrames( tooSmall, 1 ) );
    CHECK( tooSmall.empty() );

    // Legacy first-frame helper stays consistent with the streaming decoder.
    int legacyWidth2 = 0;
    int legacyHeight2 = 0;
    CHECK( ModFfmpeg::DecodeFirstVideoFrameRgba(
        data, size, legacyWidth2, legacyHeight2, output ) );
    CHECK( legacyWidth2 == width && legacyHeight2 == height );
    CHECK( output == firstFrame );

    decoder.Close();
    CHECK( !decoder.IsOpen() );

    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
