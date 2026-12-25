#ifndef MOBILE_MOD_LOADER_REWARD_CAPACITY_H
#define MOBILE_MOD_LOADER_REWARD_CAPACITY_H

#include "RewardCatalog.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    // Budgets, not mod limits. They are provisional until the engine, save
    // and UI stages define the real technical ceiling.
    struct RewardCapacityLimits
    {
        RewardCapacityLimits();

        unsigned int maxRewardsPerLevel;
        unsigned int maxTotalRewards;
    };

    struct RewardCapacityUsage
    {
        RewardCapacityUsage();

        unsigned int totalRewards;
        unsigned int maxPerLevel;
        int busiestLevel;              // 1..7, or 0 when empty
        unsigned int merchandise;
        unsigned int skins;
        unsigned int vehicles;
        unsigned int maxGalleryPages;  // skins per level / 3
        unsigned int maxVehiclePages;  // vehicles per level / 6
        unsigned long long saveBits;   // one bit per reward in the extended save
        bool withinBudget;
        std::vector< std::string > messages;
    };

    class RewardCapacity
    {
    public:
        // Gallery slot counts mirrored from the engine. They are documented
        // here because MML cannot include engine headers.
        static const unsigned int kSkinGallerySlots = 3;   // guiscreenskingallery.h:69
        static const unsigned int kVehicleGallerySlots = 6; // guiscreenvehiclegallery.h:69

        static RewardCapacityUsage Analyze(
            const std::vector< RewardCatalogEntry >& entries,
            const RewardCapacityLimits& limits );
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_CAPACITY_H
