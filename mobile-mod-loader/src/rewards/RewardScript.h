#ifndef MOBILE_MOD_LOADER_REWARD_SCRIPT_H
#define MOBILE_MOD_LOADER_REWARD_SCRIPT_H

#include <cstddef>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // One command parsed from a rewards.mfk mission script.
    struct RewardCommand
    {
        enum class Kind
        {
            BindReward,
            SetCarAttributes,
            Other
        };

        RewardCommand();

        Kind kind;
        std::string name;       // BindReward: reward name ("h_work")
        std::string fileName;   // BindReward: model path
        std::string rewardType; // "skin", "car", "fe_toy"
        std::string questType;  // "forsale", "defaultskin", ...
        int level;              // 1..7 as written in the script
        int cost;               // forsale only
        std::string seller;     // "interior", "simpson", "gil"
        std::string carName;    // SetCarAttributes
        std::string raw;        // trimmed command line
        std::size_t lineNumber;
    };

    // Line-oriented parser for the mission script subset used by rewards.
    class RewardScript
    {
    public:
        void Clear();

        // Never fails hard: malformed commands become warnings and are kept
        // as Other commands with their raw text.
        void Parse( const std::string& text );

        const std::vector< RewardCommand >& GetCommands() const;
        const std::vector< std::string >& GetWarnings() const;
        bool IsEmpty() const;

    private:
        std::vector< RewardCommand > m_Commands;
        std::vector< std::string > m_Warnings;
    };
}

#endif // MOBILE_MOD_LOADER_REWARD_SCRIPT_H
