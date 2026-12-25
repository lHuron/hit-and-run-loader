#ifndef MODHACKS_CUSTOMLIMITSHACK_H
#define MODHACKS_CUSTOMLIMITSHACK_H

//=============================================================================
// Custom Limits hack
//
// Parses every enabled mod's CustomLimits.ini and exposes validated limits.
// Integer capacity limits are merged by taking the largest requested value
// (so every enabled mod has enough capacity); optional bounds can merge in
// the other direction through GetOptionalLimit. Invalid or out-of-range
// values are clamped/ignored; absent files or keys leave engine defaults
// untouched.
//=============================================================================

class CustomLimitsHack
{
public:
    static int GetLimit( const char* section, const char* key,
                         int defaultValue, int minimum, int maximum );

    static float GetLimitFloat( const char* section, const char* key,
                                float defaultValue, float minimum,
                                float maximum );

    // Returns false only when neither a numeric value nor an explicit blank
    // value was provided (the caller should keep its own default).
    // `useOriginalValue` is set when a mod explicitly leaves the key blank
    // (for example TreeNodes BoundsMinimumY/MaximumY: use the k-d Tree value).
    // Numeric values from multiple mods are merged with minimum when
    // `mergeMinimum` is true, otherwise with maximum.
    static bool GetOptionalLimit( const char* section, const char* key,
                                  int defaultValue, int minimum, int maximum,
                                  bool mergeMinimum, int& value,
                                  bool& useOriginalValue );
};

#endif // MODHACKS_CUSTOMLIMITSHACK_H
