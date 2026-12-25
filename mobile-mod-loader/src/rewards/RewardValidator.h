#ifndef MOBILE_MOD_LOADER_REWARD_VALIDATOR_H
#define MOBILE_MOD_LOADER_REWARD_VALIDATOR_H

#include "RewardScript.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    enum class RewardIssueSeverity
    {
        Warning,
        Error
    };

    struct RewardIssue
    {
        RewardIssue()
            : severity( RewardIssueSeverity::Warning ), level( 0 )
        {
        }

        RewardIssueSeverity severity;
        std::string code;
        std::string message;
        std::string sourceMod;
        std::string rewardName;
        int level;
    };

    // Validates individual BindReward commands. Cross-entry checks (model
    // prefix collisions) live in RewardCatalog because they need the whole set.
    class RewardValidator
    {
    public:
        // Returns true when the command has no Error issue.
        static bool ValidateEntry( const RewardCommand& command,
                                   const std::string& sourceMod,
                                   std::vector< RewardIssue >& issues );

        // First six characters of the reward name, lowercased. CharacterManager
        // truncates model names to six characters (charactermanager.cpp:569-576).
        static std::string ModelKey( const RewardCommand& command );

        // Stable identity used to merge entries: merchandise is unique per
        // level and name; other rewards per level, quest and name.
        static std::string Identity( const RewardCommand& command );

        // Everything that must match for two entries with the same identity
        // to be considered the same reward.
        static std::string Payload( const RewardCommand& command );
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_VALIDATOR_H
