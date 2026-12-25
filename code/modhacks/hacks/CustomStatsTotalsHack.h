#ifndef MODHACKS_CUSTOMSTATSTOTALSHACK_H
#define MODHACKS_CUSTOMSTATSTOTALSHACK_H

//=============================================================================
// Custom Stats Totals hack
//
// Activated by the presence of CustomStatsTotals.ini (empty in FCM). When
// active, the scrapbook and percentages use the number of cars/outfits bound
// by rewards.mfk instead of the hardcoded 3/6 per-level and 21/35 totals.
//=============================================================================

class CustomStatsTotalsHack
{
public:
    static bool IsEnabled();
};

#endif // MODHACKS_CUSTOMSTATSTOTALSHACK_H
