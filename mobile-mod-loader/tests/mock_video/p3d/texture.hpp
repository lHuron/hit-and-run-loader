#ifndef MOCK_VIDEO_P3D_TEXTURE_HPP
#define MOCK_VIDEO_P3D_TEXTURE_HPP

#include <pddi/pddi.hpp>

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

class tTexture;

typedef void ( *tTextureDestroyedCallback )( tTexture* );

inline tTextureDestroyedCallback& DestroyedCallbackSlot()
{
    static tTextureDestroyedCallback callback = NULL;
    return callback;
}

inline void tSetTextureDestroyedCallback( tTextureDestroyedCallback callback )
{
    DestroyedCallbackSlot() = callback;
}

class tTexture
{
public:
    tTexture()
        : refs( 0 ), width( 0 ), height( 0 ), usageHint( PDDI_USAGE_STATIC ),
          dynamic( false )
    {
        lockInfo.bits = NULL;
    }

    bool Create( int xSize, int ySize, int bpp, int alphaDepth, int nMip,
                 pddiTextureType textureType = PDDI_TEXTYPE_RGB,
                 pddiTextureUsageHint usage = PDDI_USAGE_STATIC )
    {
        (void)bpp;
        (void)alphaDepth;
        (void)nMip;
        (void)textureType;
        if( !IsPowerOfTwo( xSize ) || !IsPowerOfTwo( ySize ) )
        {
            return false;
        }
        width = xSize;
        height = ySize;
        usageHint = usage;
        dynamic = ( usage == PDDI_USAGE_DYNAMIC );
        pixels.assign( static_cast< std::size_t >( width ) *
                       static_cast< std::size_t >( height ) * 4u, 0 );
        return true;
    }

    pddiTexture* GetTexture()
    {
        return &textureObject;
    }

    pddiLockInfo* Lock( int mip )
    {
        (void)mip;
        lockInfo.width = width;
        lockInfo.height = height;
        lockInfo.pitch = width * 4;
        lockInfo.native = 0;
        lockInfo.bits = pixels.empty() ? NULL : &pixels[ 0 ];
        return &lockInfo;
    }

    void Unlock( int mip )
    {
        (void)mip;
    }

    void SetName( const char* newName )
    {
        name = newName != NULL ? newName : "";
    }

    const std::string& GetName() const
    {
        return name;
    }

    bool IsDynamic() const
    {
        return dynamic;
    }

    unsigned char Pixel( std::size_t offset ) const
    {
        return offset < pixels.size() ? pixels[ offset ] : 0;
    }

    std::size_t PixelCount() const
    {
        return pixels.size();
    }

    void AddRef()
    {
        ++refs;
    }

    void Release()
    {
        // Match radLoadObject: freshly allocated objects start at 0 and
        // Release() destroys them when fewer than two references remain.
        if( refs < 2 )
        {
            delete this;
        }
        else
        {
            --refs;
        }
    }

    int GetRefCount() const
    {
        return refs;
    }

protected:
    virtual ~tTexture()
    {
        tTextureDestroyedCallback callback = DestroyedCallbackSlot();
        if( callback != NULL )
        {
            callback( this );
        }
    }

private:
    static bool IsPowerOfTwo( int value )
    {
        return value > 0 && ( value & ( value - 1 ) ) == 0;
    }

    int refs;
    int width;
    int height;
    pddiTextureUsageHint usageHint;
    bool dynamic;
    pddiTexture textureObject;
    pddiLockInfo lockInfo;
    std::vector< unsigned char > pixels;
    std::string name;
};

#endif
