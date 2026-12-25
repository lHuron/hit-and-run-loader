#ifndef MODHACKS_MODFFMPEGCODEC_H
#define MODHACKS_MODFFMPEGCODEC_H

#include <cstddef>
#include <vector>

//=============================================================================
// Small FFmpeg helpers shared by OggVorbisSupport and VideoTextureSupport.
// Both decode from an in-memory byte stream because mod files are only
// reachable through the VFS/RAD callbacks.
//=============================================================================

namespace ModFfmpeg
{
    // Decodes any FFmpeg-supported audio stream into interleaved signed
    // 16-bit PCM resampled to sampleRate/channels. Returns false on error or
    // when no audio samples were produced.
    bool DecodeAudioToS16( const unsigned char* data, std::size_t size,
                           int sampleRate, int channels,
                           std::vector< short >& pcm );

    // Decodes the first video frame into top-down RGBA8 bytes.
    bool DecodeFirstVideoFrameRgba( const unsigned char* data,
                                    std::size_t size,
                                    int& width, int& height,
                                    std::vector< unsigned char >& rgba );

    // Streaming/in-memory video decoder used by VideoTextureSupport.
    // Open() parses the stream and keeps a private copy of `data` so the
    // caller's buffer can be released immediately. Frames are produced as
    // top-down RGBA8. Rewind() restarts from the first frame.
    class VideoDecoder
    {
    public:
        VideoDecoder();
        ~VideoDecoder();

        bool Open( const unsigned char* data, std::size_t size );
        void Close();
        bool IsOpen() const;

        int GetWidth() const;
        int GetHeight() const;
        double GetFrameRate() const;
        double GetDurationSeconds() const;
        int GetFrameCount() const;

        bool DecodeNextFrame( std::vector< unsigned char >& rgba );
        bool Rewind();

        // Decodes every frame into one contiguous RGBA buffer while the
        // accumulated size stays <= maxBytes. Returns false and clears
        // `frames` if the clip does not fit or decoding fails.
        bool DecodeAllFrames( std::vector< unsigned char >& frames,
                              std::size_t maxBytes );

    private:
        VideoDecoder( const VideoDecoder& );
        VideoDecoder& operator=( const VideoDecoder& );

        struct Impl;
        Impl* m_Impl;
    };
}

#endif // MODHACKS_MODFFMPEGCODEC_H
