#ifndef MOBILE_MOD_LOADER_REWARD_CATALOG_H
#define MOBILE_MOD_LOADER_REWARD_CATALOG_H

#include "RewardScript.h"
#include "RewardValidator.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    // One reward with its provenance.
    struct RewardCatalogEntry
    {
        RewardCatalogEntry()
            : priority( 0 )
        {
        }

        RewardCommand command;
        std::string sourceMod;
        int priority;
        std::string sourcePath;
    };

    // Counts requested by the integration plan.
    struct RewardCatalogStats
    {
        RewardCatalogStats();

        unsigned int detected;     // BindReward commands seen
        unsigned int valid;        // passed per-entry validation
        unsigned int duplicates;   // same identity and payload, lower priority
        unsigned int incompatible;// same identity different payload or model clash
        unsigned int rejected;     // validation errors
        unsigned int publishable;  // winners after merging
    };

    struct RewardCatalogResult
    {
        RewardCatalogResult();

        RewardCatalogStats stats;
        std::vector< RewardCatalogEntry > winners;
        std::vector< RewardCatalogEntry > duplicates;
        std::vector< RewardCatalogEntry > incompatibleEntries;
        std::vector< RewardCatalogEntry > rejectedEntries;
        std::vector< RewardIssue > issues;
    };

    // Merges reward entries from every enabled mod deterministically:
    // higher priority wins, then file name, then script path and line.
    class RewardCatalog
    {
    public:
        void Clear();

        void AddScript( const std::string& modFileName,
                        int priority,
                        const std::string& sourcePath,
                        const RewardScript& script );

        const std::vector< RewardCatalogEntry >& GetEntries() const;

        // Pure: the same entries always produce the same result.
        RewardCatalogResult Build() const;

    private:
        std::vector< RewardCatalogEntry > m_Entries;
        std::vector< RewardIssue > m_ScriptIssues;
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_CATALOG_H
