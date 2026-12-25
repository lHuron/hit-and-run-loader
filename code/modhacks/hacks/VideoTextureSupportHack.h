#ifndef MODHACKS_VIDEOTEXTURESUPPORTHACK_H
#define MODHACKS_VIDEOTEXTURESUPPORTHACK_H

class tTexture;
class tEntityStore;

//=============================================================================
// Video Texture Support hack
//
// P3D shaders that reference a .rmv texture (for example
// /GameData/movies/b_squi/bart_eyeLeft.rmv) get a dynamic tTexture backed by
// FFmpeg's Bink decoder. Small clips are fully predecoded into memory; larger
// clips stream frames on a worker thread while the main thread only uploads
// the latest ready frame. When the hack is not requested or decoding fails,
// the original missing-texture behavior is preserved.
//=============================================================================

class VideoTextureSupportHack
{
public:
    // Returns NULL when the hack is not requested or the texture cannot be
    // decoded, preserving the original "missing texture" behaviour.
    // Creates/stores the texture in the load request's private entity store
    // so it is owned by the destination inventory section.
    static tTexture* CreateVideoTexture( const char* textureName,
                                         tEntityStore* store );

    // Advances animated textures. Must run on the main/render thread because
    // it updates PDDI textures; workers only decode into memory buffers.
    static void Update( unsigned int elapsedMs, bool paused );

    // Called by pure3d right before a tTexture is destroyed so its decoder
    // and worker thread can be stopped and released.
    static void OnTextureDestroyed( tTexture* texture );
};

#endif // MODHACKS_VIDEOTEXTURESUPPORTHACK_H
