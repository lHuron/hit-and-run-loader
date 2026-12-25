#ifndef MOBILE_MOD_LOADER_REWARD_COMPOSER_H
#define MOBILE_MOD_LOADER_REWARD_COMPOSER_H

#include "RewardCapacity.h"
#include "RewardCatalog.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    // Where the base reward script came from. Only the verified original may
    // authorize publication; a script from another mod is not the original.
    enum class RewardBaseOrigin
    {
        Unknown,
        OriginalGame,
        ModProvided
    };

    const char* BaseOriginName( RewardBaseOrigin origin );

    struct RewardComposition
    {
        RewardComposition();

        std::string scriptText;  // merged candidate
        bool complete;           // a verified original base is present
        bool publishable;        // complete, no errors and within budget
        std::string baseSource;
        RewardBaseOrigin baseOrigin;
        RewardCatalogResult catalog;
        RewardCapacityUsage capacity;
        std::vector< std::string > notes;
    };

    // Merges reward scripts from several mods over an optional base script.
    // It never mounts anything: callers must check `publishable`.
    class RewardComposer
    {
    public:
        // Diagnostic heuristic: the script restores the default skin and car
        // for every level (1..7). Never sufficient to authorize publication.
        static bool IsSelfContained( const RewardScript& script );

        void Clear();

        // The original game script, when it can be obtained (RAD integration).
        // The default origin is Unknown: callers must prove OriginalGame.
        void SetBaseScript( const std::string& text, const std::string& sourceName,
                            RewardBaseOrigin origin = RewardBaseOrigin::Unknown );

        void AddModScript( const std::string& modFileName,
                           int priority,
                           const std::string& sourcePath,
                           const std::string& text );

        RewardComposition Compose(
            const RewardCapacityLimits& limits = RewardCapacityLimits() ) const;

    private:
        struct ModScript
        {
            std::string modFileName;
            int priority;
            std::string sourcePath;
            std::string text;
        };

        std::string m_BaseText;
        std::string m_BaseSource;
        RewardBaseOrigin m_BaseOrigin = RewardBaseOrigin::Unknown;
        std::vector< ModScript > m_ModScripts;
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_COMPOSER_H
