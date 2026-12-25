#ifndef MODHACKS_CUSTOMINTERIORSUPPORTHACK_H
#define MODHACKS_CUSTOMINTERIORSUPPORTHACK_H

//=============================================================================
// Custom Interior Support hack (CustomInteriorSupport.ini)
//=============================================================================

class CustomInteriorSupportHack
{
public:
    struct Interior
    {
        Interior()
            : x( 0.0f ), y( 0.0f ), z( 0.0f ), radius( 24.0f ),
              levelMask( 0 ), hasMirror( false )
        {
            name[ 0 ] = '\0';
            resetAmbientCharacter[ 0 ] = '\0';
            for( int i = 0; i < 16; ++i )
            {
                mirror[ i ] = ( i == 0 || i == 5 || i == 10 || i == 15 )
                    ? 1.0f : 0.0f;
            }
        }

        char name[ 64 ];
        float x, y, z, radius;
        unsigned int levelMask; // bit 0 = level 1
        bool hasMirror;
        float mirror[ 16 ]; // row-major matrix, MirrorXX..MirrorWW
        char resetAmbientCharacter[ 64 ];
    };

    static int GetInteriors( Interior* out, int maxOut );
};

#endif // MODHACKS_CUSTOMINTERIORSUPPORTHACK_H
