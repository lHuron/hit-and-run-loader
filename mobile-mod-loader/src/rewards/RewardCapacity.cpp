#include "RewardCapacity.h"

#include <cstdio>
#include <map>

namespace MobileModLoader
{
    RewardCapacityLimits::RewardCapacityLimits()
        : maxRewardsPerLevel( 512 ),
          maxTotalRewards( 4096 )
    {
    }

    RewardCapacityUsage::RewardCapacityUsage()
        : totalRewards( 0 ), maxPerLevel( 0 ), busiestLevel( 0 ),
          merchandise( 0 ), skins( 0 ), vehicles( 0 ),
          maxGalleryPages( 0 ), maxVehiclePages( 0 ), saveBits( 0 ),
          withinBudget( true )
    {
    }

    RewardCapacityUsage RewardCapacity::Analyze(
        const std::vector< RewardCatalogEntry >& entries,
        const RewardCapacityLimits& limits )
    {
        RewardCapacityUsage usage;
        std::map< int, unsigned int > perLevel;
        std::map< int, unsigned int > skinsPerLevel;
        std::map< int, unsigned int > vehiclesPerLevel;

        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const RewardCommand& command = entries[ i ].command;
            ++perLevel[ command.level ];
            ++usage.totalRewards;
            if( command.questType == "forsale" )
            {
                ++usage.merchandise;
            }
            if( command.rewardType == "skin" )
            {
                ++usage.skins;
                ++skinsPerLevel[ command.level ];
            }
            else if( command.rewardType == "car" )
            {
                ++usage.vehicles;
                ++vehiclesPerLevel[ command.level ];
            }
        }

        for( std::map< int, unsigned int >::const_iterator it = perLevel.begin();
             it != perLevel.end(); ++it )
        {
            if( it->second > usage.maxPerLevel )
            {
                usage.maxPerLevel = it->second;
                usage.busiestLevel = it->first;
            }
        }
        for( std::map< int, unsigned int >::const_iterator it = skinsPerLevel.begin();
             it != skinsPerLevel.end(); ++it )
        {
            const unsigned int pages =
                ( it->second + kSkinGallerySlots - 1 ) / kSkinGallerySlots;
            if( pages > usage.maxGalleryPages )
            {
                usage.maxGalleryPages = pages;
            }
        }
        for( std::map< int, unsigned int >::const_iterator it = vehiclesPerLevel.begin();
             it != vehiclesPerLevel.end(); ++it )
        {
            const unsigned int pages =
                ( it->second + kVehicleGallerySlots - 1 ) / kVehicleGallerySlots;
            if( pages > usage.maxVehiclePages )
            {
                usage.maxVehiclePages = pages;
            }
        }

        usage.saveBits = usage.totalRewards; // one bit per reward, lower bound
        usage.withinBudget = usage.maxPerLevel <= limits.maxRewardsPerLevel &&
                             usage.totalRewards <= limits.maxTotalRewards;

        char message[ 160 ];
        std::snprintf( message, sizeof( message ),
                       "total=%u maxPerLevel=%u (level %d) limitPerLevel=%u limitTotal=%u",
                       usage.totalRewards, usage.maxPerLevel, usage.busiestLevel,
                       limits.maxRewardsPerLevel, limits.maxTotalRewards );
        usage.messages.push_back( message );
        if( !usage.withinBudget )
        {
            usage.messages.push_back( "reward budget exceeded" );
        }
        return usage;
    }
}
