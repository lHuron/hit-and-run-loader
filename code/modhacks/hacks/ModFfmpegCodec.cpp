#include <modhacks/hacks/ModFfmpegCodec.h>

#include <cstdint>
#include <cstring>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/error.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}

namespace
{
    struct MemoryReader
    {
        MemoryReader( const unsigned char* data, std::size_t size )
            : data( data ), size( size ), position( 0 ) {}
        const unsigned char* data;
        std::size_t size;
        std::size_t position;
    };

    int MemoryRead( void* opaque, uint8_t* buffer, int bufferSize )
    {
        MemoryReader* reader = static_cast< MemoryReader* >( opaque );
        if( reader == NULL || bufferSize <= 0 )
        {
            return 0;
        }
        if( reader->position >= reader->size )
        {
            return AVERROR_EOF;
        }
        const std::size_t available = reader->size - reader->position;
        const std::size_t count = available < static_cast< std::size_t >( bufferSize )
            ? available : static_cast< std::size_t >( bufferSize );
        std::memcpy( buffer, reader->data + reader->position, count );
        reader->position += count;
        return static_cast< int >( count );
    }

    int64_t MemorySeek( void* opaque, int64_t offset, int whence )
    {
        MemoryReader* reader = static_cast< MemoryReader* >( opaque );
        if( reader == NULL )
        {
            return -1;
        }
        if( whence & AVSEEK_SIZE )
        {
            return static_cast< int64_t >( reader->size );
        }
        whence &= ~AVSEEK_FORCE;
        int64_t target = 0;
        switch( whence )
        {
        case SEEK_SET:
            target = offset;
            break;
        case SEEK_CUR:
            target = static_cast< int64_t >( reader->position ) + offset;
            break;
        case SEEK_END:
            target = static_cast< int64_t >( reader->size ) + offset;
            break;
        default:
            return -1;
        }
        if( target < 0 )
        {
            target = 0;
        }
        if( target > static_cast< int64_t >( reader->size ) )
        {
            target = static_cast< int64_t >( reader->size );
        }
        reader->position = static_cast< std::size_t >( target );
        return target;
    }

    struct MemoryInput
    {
        MemoryInput( const unsigned char* data, std::size_t size )
            : reader( data, size ), avio( NULL ), format( NULL )
        {
        }

        ~MemoryInput()
        {
            if( format != NULL )
            {
                avformat_close_input( &format );
            }
            if( avio != NULL )
            {
                av_freep( &avio->buffer );
                avio_context_free( &avio );
            }
        }

        bool Open( const char* virtualName )
        {
            if( reader.data == NULL || reader.size == 0 )
            {
                return false;
            }
            avio = avio_alloc_context(
                static_cast< unsigned char* >( av_malloc( 4096 ) ),
                4096, 0, &reader, &MemoryRead, NULL, &MemorySeek );
            if( avio == NULL )
            {
                return false;
            }
            format = avformat_alloc_context();
            if( format == NULL )
            {
                return false;
            }
            format->pb = avio;
            format->flags |= AVFMT_FLAG_CUSTOM_IO;
            if( avformat_open_input( &format, virtualName, NULL, NULL ) < 0 )
            {
                // avformat_open_input frees the context on failure.
                format = NULL;
                return false;
            }
            if( avformat_find_stream_info( format, NULL ) < 0 )
            {
                return false;
            }
            return true;
        }

        MemoryReader reader;
        AVIOContext* avio;
        AVFormatContext* format;
    };

    void AppendSamples( std::vector< short >& pcm, const uint8_t* bytes,
                        int samples, int channels )
    {
        if( samples <= 0 || channels <= 0 )
        {
            return;
        }
        const std::size_t count = static_cast< std::size_t >( samples ) *
                                  static_cast< std::size_t >( channels );
        const std::size_t offset = pcm.size();
        pcm.resize( offset + count );
        std::memcpy( &pcm[ offset ], bytes, count * sizeof( short ) );
    }
}

struct ModFfmpeg::VideoDecoder::Impl
{
    Impl()
        : input( NULL ), streamIndex( -1 ), codec( NULL ),
          codecContext( NULL ), packet( NULL ), frame( NULL ),
          scaler( NULL ), scalerWidth( 0 ), scalerHeight( 0 ),
          scalerFormat( AV_PIX_FMT_NONE ), width( 0 ), height( 0 ),
          fps( 30.0 ), duration( 0.0 ), frameCount( 0 ),
          inputEof( false ), draining( false ), finished( false ),
          failed( false ), hasPendingPacket( false )
    {
    }

    ~Impl()
    {
        Reset();
    }

    void Reset()
    {
        if( scaler != NULL )
        {
            sws_freeContext( scaler );
            scaler = NULL;
        }
        if( packet != NULL )
        {
            av_packet_free( &packet );
        }
        if( frame != NULL )
        {
            av_frame_free( &frame );
        }
        if( codecContext != NULL )
        {
            avcodec_free_context( &codecContext );
        }
        delete input;
        input = NULL;
        streamIndex = -1;
        codec = NULL;
        scalerWidth = 0;
        scalerHeight = 0;
        scalerFormat = AV_PIX_FMT_NONE;
        width = 0;
        height = 0;
        fps = 30.0;
        duration = 0.0;
        frameCount = 0;
        inputEof = false;
        draining = false;
        finished = false;
        failed = false;
        hasPendingPacket = false;
    }

    bool OpenInternal()
    {
        if( data.empty() )
        {
            return false;
        }
        input = new MemoryInput(
            static_cast< const unsigned char* >( &data[ 0 ] ),
            data.size() );
        if( !input->Open( "memory.rmv" ) )
        {
            Reset();
            return false;
        }
        const AVCodec* foundCodec = NULL;
        streamIndex = av_find_best_stream(
            input->format, AVMEDIA_TYPE_VIDEO, -1, -1, &foundCodec, 0 );
        if( streamIndex < 0 || foundCodec == NULL )
        {
            Reset();
            return false;
        }
        codec = foundCodec;
        AVStream* stream = input->format->streams[ streamIndex ];
        codecContext = avcodec_alloc_context3( codec );
        if( codecContext == NULL ||
            avcodec_parameters_to_context( codecContext,
                                           stream->codecpar ) < 0 )
        {
            Reset();
            return false;
        }
        // One decoder thread per video keeps CPU predictable on mobile.
        codecContext->thread_count = 1;
        if( avcodec_open2( codecContext, codec, NULL ) < 0 )
        {
            Reset();
            return false;
        }

        width = codecContext->width > 0 ? codecContext->width
                                        : stream->codecpar->width;
        height = codecContext->height > 0 ? codecContext->height
                                          : stream->codecpar->height;

        AVRational frameRate = av_guess_frame_rate(
            input->format, stream, NULL );
        if( frameRate.num <= 0 || frameRate.den <= 0 )
        {
            frameRate = stream->avg_frame_rate;
        }
        if( frameRate.num <= 0 || frameRate.den <= 0 )
        {
            frameRate = stream->r_frame_rate;
        }
        const double parsedFps = av_q2d( frameRate );
        if( parsedFps > 0.1 && parsedFps < 240.0 )
        {
            fps = parsedFps;
        }
        else
        {
            fps = 30.0;
        }

        if( stream->duration != AV_NOPTS_VALUE && stream->duration > 0 )
        {
            duration = static_cast< double >( stream->duration ) *
                       av_q2d( stream->time_base );
        }
        else if( input->format->duration != AV_NOPTS_VALUE &&
                 input->format->duration > 0 )
        {
            duration = static_cast< double >( input->format->duration ) /
                       static_cast< double >( AV_TIME_BASE );
        }
        else
        {
            duration = 0.0;
        }
        frameCount = stream->nb_frames > 0
            ? static_cast< int >( stream->nb_frames ) : 0;
        if( frameCount <= 0 && duration > 0.0 )
        {
            frameCount = static_cast< int >( duration * fps + 0.5 );
        }
        if( duration <= 0.0 && frameCount > 0 )
        {
            duration = static_cast< double >( frameCount ) / fps;
        }

        packet = av_packet_alloc();
        frame = av_frame_alloc();
        if( packet == NULL || frame == NULL )
        {
            Reset();
            return false;
        }
        return true;
    }

    bool ConvertFrame( AVFrame* source, std::vector< unsigned char >& rgba )
    {
        if( source == NULL || source->width <= 0 || source->height <= 0 ||
            source->format == AV_PIX_FMT_NONE )
        {
            return false;
        }
        const AVPixelFormat format =
            static_cast< AVPixelFormat >( source->format );
        if( scaler == NULL || scalerWidth != source->width ||
            scalerHeight != source->height || scalerFormat != format )
        {
            if( scaler != NULL )
            {
                sws_freeContext( scaler );
                scaler = NULL;
            }
            scaler = sws_getContext(
                source->width, source->height, format,
                source->width, source->height, AV_PIX_FMT_RGBA,
                SWS_BILINEAR, NULL, NULL, NULL );
            scalerWidth = source->width;
            scalerHeight = source->height;
            scalerFormat = format;
            if( scaler == NULL )
            {
                return false;
            }
        }
        width = source->width;
        height = source->height;
        const std::size_t bytes =
            static_cast< std::size_t >( width ) *
            static_cast< std::size_t >( height ) * 4u;
        rgba.resize( bytes );
        uint8_t* destination[ 4 ] = { &rgba[ 0 ], NULL, NULL, NULL };
        const int destinationStride[ 4 ] = { width * 4, 0, 0, 0 };
        if( sws_scale( scaler, source->data, source->linesize, 0, height,
                       destination, destinationStride ) != height )
        {
            return false;
        }
        return true;
    }

    std::vector< unsigned char > data;
    MemoryInput* input;
    int streamIndex;
    const AVCodec* codec;
    AVCodecContext* codecContext;
    AVPacket* packet;
    AVFrame* frame;
    SwsContext* scaler;
    int scalerWidth;
    int scalerHeight;
    AVPixelFormat scalerFormat;
    int width;
    int height;
    double fps;
    double duration;
    int frameCount;
    bool inputEof;
    bool draining;
    bool finished;
    bool failed;
    bool hasPendingPacket;
};

bool ModFfmpeg::DecodeAudioToS16( const unsigned char* data, std::size_t size,
                                  int sampleRate, int channels,
                                  std::vector< short >& pcm )
{
    pcm.clear();
    if( data == NULL || size == 0 || sampleRate <= 0 ||
        channels <= 0 || channels > 8 )
    {
        return false;
    }

    MemoryInput input( data, size );
    if( !input.Open( "memory.ogg" ) )
    {
        return false;
    }

    const AVCodec* codec = NULL;
    const int streamIndex = av_find_best_stream(
        input.format, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0 );
    if( streamIndex < 0 || codec == NULL )
    {
        return false;
    }

    AVStream* stream = input.format->streams[ streamIndex ];
    AVCodecContext* codecContext = avcodec_alloc_context3( codec );
    if( codecContext == NULL )
    {
        return false;
    }
    if( avcodec_parameters_to_context( codecContext,
                                       stream->codecpar ) < 0 ||
        avcodec_open2( codecContext, codec, NULL ) < 0 )
    {
        avcodec_free_context( &codecContext );
        return false;
    }

    AVChannelLayout outLayout;
    std::memset( &outLayout, 0, sizeof( outLayout ) );
    av_channel_layout_default( &outLayout, channels );

    SwrContext* resampler = NULL;
    const int swrResult = swr_alloc_set_opts2(
        &resampler, &outLayout, AV_SAMPLE_FMT_S16, sampleRate,
        &codecContext->ch_layout, codecContext->sample_fmt,
        codecContext->sample_rate, 0, NULL );
    av_channel_layout_uninit( &outLayout );
    if( swrResult < 0 || resampler == NULL ||
        swr_init( resampler ) < 0 )
    {
        swr_free( &resampler );
        avcodec_free_context( &codecContext );
        return false;
    }

    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    if( packet == NULL || frame == NULL )
    {
        av_packet_free( &packet );
        av_frame_free( &frame );
        swr_free( &resampler );
        avcodec_free_context( &codecContext );
        return false;
    }

    uint8_t* output = NULL;
    unsigned int outputAllocated = 0;
    const auto convertFrame = [ & ]( AVFrame* source ) -> bool {
        const int inSamples = source != NULL ? source->nb_samples : 0;
        const int maxOut = av_rescale_rnd(
            swr_get_delay( resampler, codecContext->sample_rate ) + inSamples,
            sampleRate, codecContext->sample_rate, AV_ROUND_UP );
        if( maxOut <= 0 )
        {
            return true;
        }
        const int bytes = av_samples_get_buffer_size(
            NULL, channels, maxOut, AV_SAMPLE_FMT_S16, 1 );
        if( bytes <= 0 )
        {
            return false;
        }
        av_fast_malloc( &output, &outputAllocated,
                        static_cast< std::size_t >( bytes ) );
        if( output == NULL )
        {
            return false;
        }
        // FFmpeg's swr_convert() takes const uint8_t **. Copy the input
        // plane pointers into a local array so the conversion is type-safe
        // without casting away constness on AVFrame::extended_data. The input
        // side always describes the source channel count, independently of
        // the output channel count (for example stereo Vorbis -> mono RSD).
        const uint8_t* inputPlanes[ 8 ] = { NULL };
        if( source != NULL )
        {
            const int sourceChannels = source->ch_layout.nb_channels > 0
                ? source->ch_layout.nb_channels : channels;
            const int copyCount = sourceChannels < 8 ? sourceChannels : 8;
            for( int plane = 0; plane < copyCount; ++plane )
            {
                inputPlanes[ plane ] = source->extended_data[ plane ];
            }
        }
        const uint8_t** inputData = source != NULL ? inputPlanes : NULL;
        // swr_convert() advances the output pointer past the written
        // samples. Keep the allocation base and hand it a local write cursor,
        // otherwise AppendSamples would copy from the end of the buffer.
        uint8_t* writeCursor = output;
        const int converted = swr_convert(
            resampler, &writeCursor, maxOut, inputData, inSamples );
        if( converted > 0 )
        {
            AppendSamples( pcm, output, converted, channels );
        }
        return converted >= 0;
    };

    bool ok = true;
    while( ok && av_read_frame( input.format, packet ) >= 0 )
    {
        if( packet->stream_index == streamIndex )
        {
            if( avcodec_send_packet( codecContext, packet ) < 0 )
            {
                ok = false;
            }
            else
            {
                while( ok )
                {
                    const int result = avcodec_receive_frame( codecContext, frame );
                    if( result == AVERROR( EAGAIN ) ||
                        result == AVERROR_EOF )
                    {
                        break;
                    }
                    if( result < 0 )
                    {
                        ok = false;
                        break;
                    }
                    ok = convertFrame( frame );
                }
            }
        }
        av_packet_unref( packet );
    }

    if( ok )
    {
        if( avcodec_send_packet( codecContext, NULL ) >= 0 )
        {
            while( ok )
            {
                const int result = avcodec_receive_frame( codecContext, frame );
                if( result == AVERROR( EAGAIN ) || result == AVERROR_EOF )
                {
                    break;
                }
                if( result < 0 )
                {
                    ok = false;
                    break;
                }
                ok = convertFrame( frame );
            }
        }
        if( ok )
        {
            // Drain any samples left in the resampler.
            for( int pass = 0; ok && pass < 16; ++pass )
            {
                const int outSamples = av_rescale_rnd(
                    swr_get_delay( resampler, sampleRate ) + 256,
                    sampleRate, sampleRate, AV_ROUND_UP );
                if( outSamples <= 0 )
                {
                    break;
                }
                const int bytes = av_samples_get_buffer_size(
                    NULL, channels, outSamples, AV_SAMPLE_FMT_S16, 1 );
                if( bytes <= 0 )
                {
                    ok = false;
                    break;
                }
                av_fast_malloc( &output, &outputAllocated,
                                static_cast< std::size_t >( bytes ) );
                if( output == NULL )
                {
                    ok = false;
                    break;
                }
                uint8_t* writeCursor = output;
                const int converted = swr_convert( resampler, &writeCursor,
                                                   outSamples, NULL, 0 );
                if( converted <= 0 )
                {
                    break;
                }
                AppendSamples( pcm, output, converted, channels );
                if( swr_get_delay( resampler, sampleRate ) <= 0 )
                {
                    break;
                }
            }
        }
    }

    if( output != NULL )
    {
        av_free( output );
    }
    av_packet_free( &packet );
    av_frame_free( &frame );
    swr_free( &resampler );
    avcodec_free_context( &codecContext );
    return ok && !pcm.empty();
}

bool ModFfmpeg::DecodeFirstVideoFrameRgba( const unsigned char* data,
                                           std::size_t size,
                                           int& width, int& height,
                                           std::vector< unsigned char >& rgba )
{
    rgba.clear();
    width = 0;
    height = 0;

    VideoDecoder decoder;
    if( !decoder.Open( data, size ) ||
        !decoder.DecodeNextFrame( rgba ) )
    {
        rgba.clear();
        return false;
    }
    const int decodedWidth = decoder.GetWidth();
    const int decodedHeight = decoder.GetHeight();
    const std::size_t expected =
        static_cast< std::size_t >( decodedWidth ) *
        static_cast< std::size_t >( decodedHeight ) * 4u;
    if( decodedWidth <= 0 || decodedHeight <= 0 ||
        expected == 0 || rgba.size() != expected )
    {
        rgba.clear();
        return false;
    }
    width = decodedWidth;
    height = decodedHeight;
    return true;
}

ModFfmpeg::VideoDecoder::VideoDecoder() : m_Impl( new Impl() )
{
}

ModFfmpeg::VideoDecoder::~VideoDecoder()
{
    delete m_Impl;
    m_Impl = NULL;
}

bool ModFfmpeg::VideoDecoder::Open( const unsigned char* data, std::size_t size )
{
    if( m_Impl == NULL )
    {
        return false;
    }
    m_Impl->Reset();
    m_Impl->data.clear();
    if( data == NULL || size == 0 )
    {
        return false;
    }
    m_Impl->data.assign( data, data + size );
    if( !m_Impl->OpenInternal() )
    {
        m_Impl->data.clear();
        return false;
    }
    return true;
}

void ModFfmpeg::VideoDecoder::Close()
{
    if( m_Impl != NULL )
    {
        m_Impl->Reset();
        m_Impl->data.clear();
    }
}

bool ModFfmpeg::VideoDecoder::IsOpen() const
{
    return m_Impl != NULL && m_Impl->codecContext != NULL;
}

int ModFfmpeg::VideoDecoder::GetWidth() const
{
    return m_Impl != NULL ? m_Impl->width : 0;
}

int ModFfmpeg::VideoDecoder::GetHeight() const
{
    return m_Impl != NULL ? m_Impl->height : 0;
}

double ModFfmpeg::VideoDecoder::GetFrameRate() const
{
    return m_Impl != NULL ? m_Impl->fps : 30.0;
}

double ModFfmpeg::VideoDecoder::GetDurationSeconds() const
{
    return m_Impl != NULL ? m_Impl->duration : 0.0;
}

int ModFfmpeg::VideoDecoder::GetFrameCount() const
{
    return m_Impl != NULL ? m_Impl->frameCount : 0;
}

bool ModFfmpeg::VideoDecoder::DecodeNextFrame( std::vector< unsigned char >& rgba )
{
    if( m_Impl == NULL || m_Impl->codecContext == NULL ||
        m_Impl->finished )
    {
        return false;
    }
    Impl* impl = m_Impl;
    for( ;; )
    {
        const int receive = avcodec_receive_frame( impl->codecContext, impl->frame );
        if( receive == 0 )
        {
            if( !impl->ConvertFrame( impl->frame, rgba ) )
            {
                impl->failed = true;
                impl->finished = true;
                return false;
            }
            return true;
        }
        if( receive == AVERROR_EOF )
        {
            impl->finished = true;
            return false;
        }
        if( receive != AVERROR( EAGAIN ) && receive != 0 )
        {
            impl->failed = true;
            impl->finished = true;
            return false;
        }
        if( impl->draining )
        {
            impl->finished = true;
            return false;
        }

        if( !impl->hasPendingPacket )
        {
            if( impl->inputEof )
            {
                impl->draining = true;
                const int send = avcodec_send_packet( impl->codecContext, NULL );
                if( send < 0 && send != AVERROR_EOF &&
                    send != AVERROR( EAGAIN ) )
                {
                    impl->failed = true;
                    impl->finished = true;
                    return false;
                }
                continue;
            }
            const int read = av_read_frame( impl->input->format, impl->packet );
            if( read == AVERROR_EOF )
            {
                impl->inputEof = true;
                continue;
            }
            if( read < 0 )
            {
                impl->failed = true;
                impl->finished = true;
                return false;
            }
            if( impl->packet->stream_index != impl->streamIndex )
            {
                av_packet_unref( impl->packet );
                continue;
            }
            impl->hasPendingPacket = true;
        }

        const int send = avcodec_send_packet( impl->codecContext, impl->packet );
        if( send == AVERROR( EAGAIN ) )
        {
            continue;
        }
        av_packet_unref( impl->packet );
        impl->hasPendingPacket = false;
        if( send < 0 )
        {
            impl->failed = true;
            impl->finished = true;
            return false;
        }
    }
}

bool ModFfmpeg::VideoDecoder::Rewind()
{
    if( m_Impl == NULL || m_Impl->data.empty() )
    {
        return false;
    }
    m_Impl->Reset();
    return m_Impl->OpenInternal();
}

bool ModFfmpeg::VideoDecoder::DecodeAllFrames(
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
    if( count == 0 || m_Impl->failed )
    {
        frames.clear();
        return false;
    }
    m_Impl->frameCount = count;
    return true;
}
