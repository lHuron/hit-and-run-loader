#ifndef MOBILE_MOD_LOADER_STABLE_REWARD_ID_H
#define MOBILE_MOD_LOADER_STABLE_REWARD_ID_H

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Inputs that define a reward independently of its position in any array.
    struct RewardIdentity
    {
        RewardIdentity();
        RewardIdentity( const std::string& modIdentity,
                        const std::string& rewardName,
                        const std::string& rewardType,
                        int level );

        std::string modIdentity;
        std::string rewardName;
        std::string rewardType;
        int level;
    };

    // 128-bit truncated identifier rendered as 32 lowercase hex characters.
    struct StableRewardId
    {
        StableRewardId();

        bool IsValid() const;
        const std::string& GetValue() const;
        const std::string& GetCanonicalKey() const;
        bool operator==( const StableRewardId& other ) const;
        bool operator!=( const StableRewardId& other ) const;

    private:
        friend class StableRewardIdFactory;
        friend class StableRewardIdRegistry;

        std::string m_Value;
        std::string m_CanonicalKey;
    };

    class StableRewardIdFactory
    {
    public:
        // ASCII lowercase, trimmed and with whitespace runs collapsed to one
        // space. Rejects empty values, control characters and the '|'/'='
        // delimiters used by the canonical key. Bytes >= 0x80 are preserved
        // (no Unicode normalization; the limitation is documented).
        static bool NormalizeComponent( const std::string& value,
                                        std::string& out,
                                        std::string& error );

        // Prefers the mod's InternalName; falls back to the .lmlm stem.
        static bool ModIdentity( const std::string& internalName,
                                 const std::string& archiveFileName,
                                 std::string& out,
                                 std::string& error );

        // "mml1|mod=<id>|reward=<name>|type=<type>|level=<n>". Returns an empty
        // string and fills `error` when the identity is invalid.
        static std::string BuildCanonicalKey( const RewardIdentity& identity,
                                             std::string& error );

        // SHA-256 of the canonical key, truncated to 128 bits (32 hex).
        static std::string HashCanonicalKey( const std::string& canonicalKey );

        static StableRewardId Create( const RewardIdentity& identity,
                                      std::string& error );

        // Rebuilds an identifier read from persistent storage. The canonical
        // key is trusted only after the stored value is confirmed to be its
        // truncated SHA-256, so a corrupted sidecar cannot silently bind a
        // purchase to a different reward.
        static bool Restore( const std::string& value,
                             const std::string& canonicalKey,
                             StableRewardId& out );
    };

    // In-memory collision dictionary. It already separates logical duplicates
    // from truncated-hash collisions so it can back the future .mmlext
    // dictionary without changing its semantics.
    class StableRewardIdRegistry
    {
    public:
        typedef std::string ( *Hasher )( const std::string& canonicalKey );

        explicit StableRewardIdRegistry( Hasher hasher = NULL );

        enum class InsertResult
        {
            Added,
            SameIdentity, // the logical identity was already registered
            Collision,    // a different identity produced the same id
            Invalid       // incomplete or unsafe identity
        };

        InsertResult Insert( const RewardIdentity& identity,
                             StableRewardId& out,
                             std::string& error );

        std::size_t Size() const;
        std::vector< StableRewardId > GetEntries() const;

    private:
        struct Entry
        {
            StableRewardId id;
            RewardIdentity identity;
        };

        Hasher m_Hasher;
        std::map< std::string, std::size_t > m_ByCanonical;
        std::map< std::string, std::size_t > m_ById;
        std::vector< Entry > m_Entries;
    };
}

#endif // MOBILE_MOD_LOADER_STABLE_REWARD_ID_H
