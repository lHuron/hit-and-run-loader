#ifndef MODHACKS_CUSTOMDIALOGUECHARACTERCODESHACK_H
#define MODHACKS_CUSTOMDIALOGUECHARACTERCODESHACK_H

//=============================================================================
// Custom Dialogue Character Codes hack
//
// Parses CustomDialogueCharacterCodes.ini:
//   [NongenericOutfits]  outfit/name = generic character or ped group name
//   [CharacterCodes]      character name = 3-letter dialogue filename code
//=============================================================================

#include <p3d/p3dtypes.hpp>

#include <string>

class CustomDialogueCharacterCodesHack
{
public:
    // Maps a nongeneric outfit/character UID to the generic character UID.
    // Returns 0 when the mod does not define a mapping for it.
    static tUID ResolveNongenericOutfit( tUID characterUID );

    // Dialogue filename character field -> character UID.
    static tUID GetCharacterUIDForCode( const char* code );

    // Character UID -> dialogue filename code (for diagnostics/names).
    static bool GetCharacterCodeForUID( tUID characterUID, std::string& code );
};

#endif // MODHACKS_CUSTOMDIALOGUECHARACTERCODESHACK_H
