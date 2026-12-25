#include <modhacks/hacks/OggVorbisSupportHack.h>

#include <modhacks/hacks/ModFfmpegCodec.h>
#include <MobileModLoader.h>

#include <cstring>
#include <string>
#include <vector>

namespace
{
    const int kRsdSampleRate = 24000;
    const int kRsdChannels = 1;
    const int kRsdHeaderOffset = 2048;

    void WriteU32LE( std::string& out, std::size_t offset, unsigned int value )
    {
        out[ offset + 0 ] = static_cast< char >( value & 0xFFu );
        out[ offset + 1 ] = static_cast< char >( ( value >> 8 ) & 0xFFu );
        out[ offset + 2 ] = static_cast< char >( ( value >> 16 ) & 0xFFu );
        out[ offset + 3 ] = static_cast< char >( ( value >> 24 ) & 0xFFu );
    }

    bool ConvertOggToRsd( const std::string& gamePath,
                          const std::string& requestedFormat,
                          const std::vector< unsigned char >& input,
                          std::string& output )
    {
        if( requestedFormat != "rsd" || input.empty() )
        {
            return false;
        }
        std::vector< short > pcm;
        if( !ModFfmpeg::DecodeAudioToS16(
                &input[ 0 ], input.size(), kRsdSampleRate, kRsdChannels,
                pcm ) )
        {
            return false;
        }
        output.assign( kRsdHeaderOffset, '\0' );
        std::memcpy( &output[ 0 ], "RSD4", 4 );
        std::memcpy( &output[ 4 ], "PCM ", 4 );
        WriteU32LE( output, 8, static_cast< unsigned int >( kRsdChannels ) );
        WriteU32LE( output, 12, 16u );
        WriteU32LE( output, 16,
                    static_cast< unsigned int >( kRsdSampleRate ) );
        const std::size_t bytes = pcm.size() * sizeof( short );
        output.append( reinterpret_cast< const char* >( &pcm[ 0 ] ), bytes );
        (void)gamePath;
        return true;
    }
}

void OggVorbisSupportHack::Install()
{
    MobileModLoader::SetModFileTransformHook( &ConvertOggToRsd );
}
