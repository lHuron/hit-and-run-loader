#ifndef MODHACKS_CUSTOMSAVEDATAHACK_H
#define MODHACKS_CUSTOMSAVEDATAHACK_H

//=============================================================================
// CustomSaveData / CustomModSaveData capability helpers.
//
// These are launcher "HackRequire" capabilities (hidden from the Hacks tab).
// They become available when a hack/mod that requires them is active, or when
// the capability is switched on in ModLoader.ini directly.
//=============================================================================

class CustomSaveDataHack
{
public:
    static bool IsCustomSaveDataEnabled();
    static bool IsCustomModSaveDataEnabled();
};

#endif // MODHACKS_CUSTOMSAVEDATAHACK_H
