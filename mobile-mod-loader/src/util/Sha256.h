#ifndef MOBILE_MOD_LOADER_SHA256_H
#define MOBILE_MOD_LOADER_SHA256_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace MobileModLoader
{
    // Minimal SHA-256 used to identify .lmlm contents. Stat fields alone
    // cannot detect a file changed while preserving size and mtime.
    class Sha256
    {
    public:
        Sha256();

        void Update( const void* data, std::size_t size );
        std::string FinalHex();

        static bool HashFile( const std::string& path, std::string& hex,
                              std::string& error );
        static std::string HashString( const std::string& text );

    private:
        void Transform( const unsigned char block[ 64 ] );

        std::uint32_t m_State[ 8 ];
        std::uint64_t m_BitCount;
        unsigned char m_Buffer[ 64 ];
        std::size_t m_BufferSize;
    };
}

#endif // MOBILE_MOD_LOADER_SHA256_H
