#ifndef MOCK_VIDEO_PDDI_PPDI_HPP
#define MOCK_VIDEO_PDDI_PPDI_HPP

enum pddiTextureUsageHint
{
    PDDI_USAGE_STATIC = 0,
    PDDI_USAGE_DYNAMIC = 1
};

enum pddiTextureType
{
    PDDI_TEXTYPE_RGB = 0
};

class pddiTexture
{
public:
    pddiTexture() : dummy( 0 ) {}
    int dummy;
};

struct pddiLockInfo
{
    pddiLockInfo()
        : width( 0 ), height( 0 ), pitch( 0 ), native( 0 ), bits( 0 )
    {
    }

    int width;
    int height;
    int pitch;
    int native;
    void* bits;
};

#endif
