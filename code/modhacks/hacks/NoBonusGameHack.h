#ifndef MODHACKS_NOBONUSGAMEHACK_H
#define MODHACKS_NOBONUSGAMEHACK_H

//=============================================================================
// NoBonusGame.
//
// Makes the bonus game (Super Sprint / Mini Game menu entry) unavailable,
// overriding UnlockBonusGame when both are requested.
//=============================================================================

class NoBonusGameHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_NOBONUSGAMEHACK_H
