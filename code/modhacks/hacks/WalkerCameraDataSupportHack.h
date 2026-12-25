#ifndef MODHACKS_WALKERCAMERADATASUPPORTHACK_H
#define MODHACKS_WALKERCAMERADATASUPPORTHACK_H

//=============================================================================
// WalkerCameraDataSupport.
//
// Restores the Walker Camera Data chunk values loaded from character / map
// Pure3D files (min/max magnitude, elevation and target offset). The legacy
// WalkerCameraDataBugFixTest spelling resolves through the hack alias table.
//=============================================================================

class WalkerCameraDataSupportHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_WALKERCAMERADATASUPPORTHACK_H
