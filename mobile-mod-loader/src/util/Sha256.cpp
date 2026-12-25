#include "Sha256.h"

#include <cstdio>
#include <cstring>
#include <fstream>

namespace MobileModLoader
{
    namespace
    {
        const std::uint32_t kConstants[ 64 ] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
            0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
            0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
            0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
            0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
            0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
            0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
            0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
            0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
        };

        std::uint32_t RotateRight( std::uint32_t value, int bits )
        {
            return ( value >> bits ) | ( value << ( 32 - bits ) );
        }

        std::uint32_t ReadBigEndian32( const unsigned char* data )
        {
            return ( static_cast< std::uint32_t >( data[ 0 ] ) << 24 )
                 | ( static_cast< std::uint32_t >( data[ 1 ] ) << 16 )
                 | ( static_cast< std::uint32_t >( data[ 2 ] ) << 8 )
                 | static_cast< std::uint32_t >( data[ 3 ] );
        }
    }

    Sha256::Sha256()
        : m_BitCount( 0 ),
          m_BufferSize( 0 )
    {
        m_State[ 0 ] = 0x6a09e667u;
        m_State[ 1 ] = 0xbb67ae85u;
        m_State[ 2 ] = 0x3c6ef372u;
        m_State[ 3 ] = 0xa54ff53au;
        m_State[ 4 ] = 0x510e527fu;
        m_State[ 5 ] = 0x9b05688cu;
        m_State[ 6 ] = 0x1f83d9abu;
        m_State[ 7 ] = 0x5be0cd19u;
    }

    void Sha256::Transform( const unsigned char block[ 64 ] )
    {
        std::uint32_t w[ 64 ];
        for( int i = 0; i < 16; ++i )
        {
            w[ i ] = ReadBigEndian32( block + i * 4 );
        }
        for( int i = 16; i < 64; ++i )
        {
            const std::uint32_t s0 =
                RotateRight( w[ i - 15 ], 7 ) ^ RotateRight( w[ i - 15 ], 18 ) ^ ( w[ i - 15 ] >> 3 );
            const std::uint32_t s1 =
                RotateRight( w[ i - 2 ], 17 ) ^ RotateRight( w[ i - 2 ], 19 ) ^ ( w[ i - 2 ] >> 10 );
            w[ i ] = w[ i - 16 ] + s0 + w[ i - 7 ] + s1;
        }

        std::uint32_t a = m_State[ 0 ];
        std::uint32_t b = m_State[ 1 ];
        std::uint32_t c = m_State[ 2 ];
        std::uint32_t d = m_State[ 3 ];
        std::uint32_t e = m_State[ 4 ];
        std::uint32_t f = m_State[ 5 ];
        std::uint32_t g = m_State[ 6 ];
        std::uint32_t h = m_State[ 7 ];

        for( int i = 0; i < 64; ++i )
        {
            const std::uint32_t s1 =
                RotateRight( e, 6 ) ^ RotateRight( e, 11 ) ^ RotateRight( e, 25 );
            const std::uint32_t ch = ( e & f ) ^ ( ( ~e ) & g );
            const std::uint32_t temp1 = h + s1 + ch + kConstants[ i ] + w[ i ];
            const std::uint32_t s0 =
                RotateRight( a, 2 ) ^ RotateRight( a, 13 ) ^ RotateRight( a, 22 );
            const std::uint32_t maj = ( a & b ) ^ ( a & c ) ^ ( b & c );
            const std::uint32_t temp2 = s0 + maj;

            h = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        m_State[ 0 ] += a;
        m_State[ 1 ] += b;
        m_State[ 2 ] += c;
        m_State[ 3 ] += d;
        m_State[ 4 ] += e;
        m_State[ 5 ] += f;
        m_State[ 6 ] += g;
        m_State[ 7 ] += h;
    }

    void Sha256::Update( const void* data, std::size_t size )
    {
        const unsigned char* bytes = static_cast< const unsigned char* >( data );
        m_BitCount += static_cast< std::uint64_t >( size ) * 8;

        while( size > 0 )
        {
            const std::size_t space = 64 - m_BufferSize;
            const std::size_t take = size < space ? size : space;
            std::memcpy( m_Buffer + m_BufferSize, bytes, take );
            m_BufferSize += take;
            bytes += take;
            size -= take;

            if( m_BufferSize == 64 )
            {
                Transform( m_Buffer );
                m_BufferSize = 0;
            }
        }
    }

    std::string Sha256::FinalHex()
    {
        const std::uint64_t bitCount = m_BitCount;
        const unsigned char padding = 0x80;
        Update( &padding, 1 );
        const unsigned char zero = 0;
        while( m_BufferSize != 56 )
        {
            Update( &zero, 1 );
        }

        unsigned char length[ 8 ];
        for( int i = 0; i < 8; ++i )
        {
            length[ i ] = static_cast< unsigned char >( bitCount >> ( 56 - i * 8 ) );
        }
        Update( length, 8 );

        char hex[ 65 ];
        for( int i = 0; i < 8; ++i )
        {
            std::snprintf( hex + i * 8, 9, "%08x", m_State[ i ] );
        }
        hex[ 64 ] = '\0';
        return std::string( hex );
    }

    bool Sha256::HashFile( const std::string& path, std::string& hex,
                           std::string& error )
    {
        hex.clear();
        error.clear();

        std::ifstream input( path.c_str(), std::ios::in | std::ios::binary );
        if( !input.is_open() )
        {
            error = "cannot open file for hashing: " + path;
            return false;
        }

        Sha256 hash;
        unsigned char buffer[ 64 * 1024 ];
        while( input )
        {
            input.read( reinterpret_cast< char* >( buffer ), sizeof( buffer ) );
            const std::streamsize read = input.gcount();
            if( read > 0 )
            {
                hash.Update( buffer, static_cast< std::size_t >( read ) );
            }
        }
        if( !input.eof() )
        {
            error = "read error while hashing: " + path;
            return false;
        }

        hex = hash.FinalHex();
        return true;
    }

    std::string Sha256::HashString( const std::string& text )
    {
        Sha256 hash;
        hash.Update( text.data(), text.size() );
        return hash.FinalHex();
    }
}
