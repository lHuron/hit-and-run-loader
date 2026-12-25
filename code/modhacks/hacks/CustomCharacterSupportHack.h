#ifndef MODHACKS_CUSTOMCHARACTERSUPPORTHACK_H
#define MODHACKS_CUSTOMCHARACTERSUPPORTHACK_H

//=============================================================================
// Custom Character Support hack
//
// Parses CustomCharacterSupport.ini:
//   [CHARNAME]
//   BlendModeSupport=1
//   IsLisa=1
//   IsMarge=0
//   IdleAnimationWeight=5
//   IdleAnimationWeight=3
//   IdleAnimationWeight=2
//
// Without a section (or without the hack) the engine keeps its original
// defaults: alpha-only character shaders, IsLisa for "lisa"/"l_*", IsMarge
// for "marge"/"m_*" and the fixed 50/30/20 idle animation distribution.
//=============================================================================

class CustomCharacterSupportHack
{
public:
    static bool GetBlendModeSupport( const char* characterName );
    static bool GetIsLisa( const char* characterName, bool fallback );
    static bool GetIsMarge( const char* characterName, bool fallback );

    // Copies up to maxOut positive idle weights in file order. Returns 0
    // when the character has no IdleAnimationWeight entries.
    static int GetIdleAnimationWeights( const char* characterName,
                                        float* out, int maxOut );
};

#endif // MODHACKS_CUSTOMCHARACTERSUPPORTHACK_H
