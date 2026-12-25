#ifndef MOBILE_MOD_LOADER_MOD_SOURCE_H
#define MOBILE_MOD_LOADER_MOD_SOURCE_H

namespace MobileModLoader
{
    // Where a file inside a .lmlm is mounted from. CustomFiles is the
    // historical override root; AdditionalFiles supplies files at the game
    // root; CustomText and Resources are reserved for their future providers.
    enum class ModSourceRoot
    {
        CustomFiles = 0,
        AdditionalFiles = 1,
        CustomText = 2,
        Resources = 3
    };

    // Lower rank wins inside the same mod (CustomFiles over AdditionalFiles).
    inline int ModSourceRank( ModSourceRoot root )
    {
        return static_cast< int >( root );
    }
}

#endif // MOBILE_MOD_LOADER_MOD_SOURCE_H
