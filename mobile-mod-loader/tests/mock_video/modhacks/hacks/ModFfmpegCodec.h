#ifndef MOCK_VIDEO_MODFFMPEGCODEC_H
#define MOCK_VIDEO_MODFFMPEGCODEC_H

#include <atomic>
#include <cstddef>
#include <cstring>
#include <vector>

// Deterministic in-process video decoder used by the host tests for
// VideoTextureSupportHack. The encoded "file" is only a header; each frame is
// synthesized with a recognizable first pixel so uploads can be verified.

namespace MockVideo
{
    struct FakeVideoHeader
    {
        char magic[ 8 ];
        int width;
        int height;
        int frames;
        int id;
        double fps;
    };

    inline std::vector< unsigned char > MakeFakeVideo(
        int width, int height, int frames, double fps, int id )
    {
        FakeVideoHeader header;
        std::memset( &header, 0, sizeof( header ) );
        std::memcpy( header.magic, "MVID0001", 8 );
        header.width = width;
        header.height = height;
        header.frames = frames;
        header.id = id;
        header.fps = fps;
        std::vector< unsigned char > bytes( sizeof( header ) );
        std::memcpy( &bytes[ 0 ], &header, sizeof( header ) );
        return bytes;
    }

    inline std::atomic< unsigned long long >& DecodeCalls()
    {
        static std::atomic< unsigned long long > calls( 0 );
        return calls;
    }
}

namespace ModFfmpeg
{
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
        bool DecodeAllFrames( std::vector< unsigned char >& frames,
                              std::size_t maxBytes );

    private:
        struct Impl;
        Impl* m_Impl;
    };

    struct VideoDecoder::Impl
    {
        Impl()
            : valid( false ), width( 0 ), height( 0 ), frames( 0 ), id( 0 ),
              fps( 30.0 ), nextFrame( 0 )
        {
        }

        bool valid;
        int width;
        int height;
        int frames;
        int id;
        double fps;
        int nextFrame;
    };
}

inline ModFfmpeg::VideoDecoder::VideoDecoder() : m_Impl( new Impl() )
{
}

inline ModFfmpeg::VideoDecoder::~VideoDecoder()
{
    delete m_Impl;
}

inline bool ModFfmpeg::VideoDecoder::Open( const unsigned char* data,
                                           std::size_t size )
{
    m_Impl->valid = false;
    if( data == NULL || size < sizeof( MockVideo::FakeVideoHeader ) )
    {
        return false;
    }
    MockVideo::FakeVideoHeader header;
    std::memcpy( &header, data, sizeof( header ) );
    if( std::memcmp( header.magic, "MVID0001", 8 ) != 0 ||
        header.width <= 0 || header.height <= 0 || header.frames <= 0 ||
        header.fps <= 0.0 )
    {
        return false;
    }
    m_Impl->width = header.width;
    m_Impl->height = header.height;
    m_Impl->frames = header.frames;
    m_Impl->id = header.id;
    m_Impl->fps = header.fps;
    m_Impl->nextFrame = 0;
    m_Impl->valid = true;
    return true;
}

inline void ModFfmpeg::VideoDecoder::Close()
{
    m_Impl->valid = false;
    m_Impl->nextFrame = 0;
}

inline bool ModFfmpeg::VideoDecoder::IsOpen() const
{
    return m_Impl->valid;
}

inline int ModFfmpeg::VideoDecoder::GetWidth() const
{
    return m_Impl->valid ? m_Impl->width : 0;
}

inline int ModFfmpeg::VideoDecoder::GetHeight() const
{
    return m_Impl->valid ? m_Impl->height : 0;
}

inline double ModFfmpeg::VideoDecoder::GetFrameRate() const
{
    return m_Impl->valid ? m_Impl->fps : 30.0;
}

inline double ModFfmpeg::VideoDecoder::GetDurationSeconds() const
{
    return m_Impl->valid
        ? static_cast< double >( m_Impl->frames ) / m_Impl->fps : 0.0;
}

inline int ModFfmpeg::VideoDecoder::GetFrameCount() const
{
    return m_Impl->valid ? m_Impl->frames : 0;
}

inline bool ModFfmpeg::VideoDecoder::DecodeNextFrame(
    std::vector< unsigned char >& rgba )
{
    if( !m_Impl->valid || m_Impl->nextFrame >= m_Impl->frames )
    {
        return false;
    }
    MockVideo::DecodeCalls().fetch_add( 1 );
    const std::size_t bytes =
        static_cast< std::size_t >( m_Impl->width ) *
        static_cast< std::size_t >( m_Impl->height ) * 4u;
    rgba.assign( bytes, 0 );
    if( !rgba.empty() )
    {
        rgba[ 0 ] = static_cast< unsigned char >( m_Impl->nextFrame + 1 );
        rgba[ 1 ] = static_cast< unsigned char >( m_Impl->id );
    }
    ++m_Impl->nextFrame;
    return true;
}

inline bool ModFfmpeg::VideoDecoder::Rewind()
{
    if( !m_Impl->valid )
    {
        return false;
    }
    m_Impl->nextFrame = 0;
    return true;
}

inline bool ModFfmpeg::VideoDecoder::DecodeAllFrames(
    std::vector< unsigned char >& frames, std::size_t maxBytes )
{
    frames.clear();
    if( !Rewind() )
    {
        return false;
    }
    const std::size_t frameBytes =
        static_cast< std::size_t >( m_Impl->width ) *
        static_cast< std::size_t >( m_Impl->height ) * 4u;
    if( frameBytes == 0 || frameBytes > maxBytes )
    {
        return false;
    }
    std::vector< unsigned char > frame;
    int count = 0;
    while( DecodeNextFrame( frame ) )
    {
        if( frame.size() != frameBytes ||
            frames.size() > maxBytes - frame.size() )
        {
            frames.clear();
            return false;
        }
        frames.insert( frames.end(), frame.begin(), frame.end() );
        ++count;
    }
    if( count == 0 || count != m_Impl->frames )
    {
        frames.clear();
        return false;
    }
    m_Impl->frames = count;
    return true;
}

#endif
