#ifndef MODHACKS_OGGVORBISSUPPORTHACK_H
#define MODHACKS_OGGVORBISSUPPORTHACK_H

//=============================================================================
// Ogg Vorbis Support hack (requires CustomAudioFormatSupport)
//
// Installs the game-side transform hook used by the loader when a mod
// requires OggVorbisSupport and provides a .ogg for a .rsd path. The OGG
// stream is decoded with FFmpeg and wrapped in a PCM RSD container so the
// existing radSound pipeline can play it unchanged.
//=============================================================================

class OggVorbisSupportHack
{
public:
    // Safe to call more than once.
    static void Install();
};

#endif // MODHACKS_OGGVORBISSUPPORTHACK_H
