#include "StableRewardId.h"

#include "util/PathUtils.h"
#include "util/Sha256.h"

namespace MobileModLoader
{
    namespace
    {
        bool IsRewardNameCharacter( char c )
        {
            return ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) ||
                   c == '_' || c == '-';
        }

        bool HasOnlyRewardNameCharacters( const std::string& value )
        {
            for ( std::size_t i = 0; i < value.size(); ++i )
            {
                if( !IsRewardNameCharacter( value[ i ] ) )
                {
                    return false;
                }
            }
            return true;
        }
    }

    RewardIdentity::RewardIdentity()
        : level( 0 )
    {
    }

    RewardIdentity::RewardIdentity( const std::string& modIdentity,
                                    const std::string& rewardName,
                                    const std::string& rewardType,
                                    int level )
        : modIdentity( modIdentity ),
          rewardName( rewardName ),
          rewardType( rewardType ),
          level( level )
    {
    }

    StableRewardId::StableRewardId()
    {
    }

    bool StableRewardId::IsValid() const
    {
        return !m_Value.empty();
    }

    const std::string& StableRewardId::GetValue() const
    {
        return m_Value;
    }

    const std::string& StableRewardId::GetCanonicalKey() const
    {
        return m_CanonicalKey;
    }

    bool StableRewardId::operator==( const StableRewardId& other ) const
    {
        return m_Value == other.m_Value && m_CanonicalKey == other.m_CanonicalKey;
    }

    bool StableRewardId::operator!=( const StableRewardId& other ) const
    {
        return !( *this == other );
    }

    bool StableRewardIdFactory::NormalizeComponent( const std::string& value,
                                                    std::string& out,
                                                    std::string& error )
    {
        out.clear();
        error.clear();

        std::string collapsed;
        bool pendingSpace = false;
        for ( std::size_t i = 0; i < value.size(); ++i )
        {
            const unsigned char c = static_cast< unsigned char >( value[ i ] );
            if( c == ' ' || c == '\t' || c == '\r' || c == '\n' )
            {
                if( !collapsed.empty() )
                {
                    pendingSpace = true;
                }
                continue;
            }
            if( c < 0x20 || c == 0x7F )
            {
                error = "control character in identity component";
                return false;
            }
            if( c == '|' || c == '=' )
            {
                error = "reserved delimiter in identity component";
                return false;
            }
            if( pendingSpace )
            {
                collapsed += ' ';
                pendingSpace = false;
            }
            if( c >= 'A' && c <= 'Z' )
            {
                collapsed += static_cast< char >( c - 'A' + 'a' );
            }
            else
            {
                collapsed += static_cast< char >( c );
            }
        }

        if( collapsed.empty() )
        {
            error = "empty identity component";
            return false;
        }
        out = collapsed;
        return true;
    }

    bool StableRewardIdFactory::ModIdentity( const std::string& internalName,
                                             const std::string& archiveFileName,
                                             std::string& out,
                                             std::string& error )
    {
        if( !internalName.empty() )
        {
            return NormalizeComponent( internalName, out, error );
        }

        std::string stem = archiveFileName;
        const std::size_t separator = stem.find_last_of( "/\\" );
        if( separator != std::string::npos )
        {
            stem = stem.substr( separator + 1 );
        }
        const std::string suffix( ".lmlm" );
        if( stem.size() > suffix.size() &&
            PathUtils::ToLowerAscii(
                stem.substr( stem.size() - suffix.size() ) ) == suffix )
        {
            stem = stem.substr( 0, stem.size() - suffix.size() );
        }
        return NormalizeComponent( stem, out, error );
    }

    std::string StableRewardIdFactory::BuildCanonicalKey(
        const RewardIdentity& identity,
        std::string& error )
    {
        error.clear();

        std::string mod;
        std::string name;
        std::string type;
        if( !NormalizeComponent( identity.modIdentity, mod, error ) )
        {
            error = "mod identity: " + error;
            return std::string();
        }
        if( !NormalizeComponent( identity.rewardName, name, error ) )
        {
            error = "reward name: " + error;
            return std::string();
        }
        if( name.size() > 15 )
        {
            error = "reward name exceeds 15 characters";
            return std::string();
        }
        if( !HasOnlyRewardNameCharacters( name ) )
        {
            error = "reward name may only contain a-z, 0-9, '_' and '-'";
            return std::string();
        }
        if( !NormalizeComponent( identity.rewardType, type, error ) )
        {
            error = "reward type: " + error;
            return std::string();
        }
        if( !HasOnlyRewardNameCharacters( type ) )
        {
            error = "reward type may only contain a-z, 0-9, '_' and '-'";
            return std::string();
        }
        if( identity.level < 1 || identity.level > 7 )
        {
            error = "level must be 1..7";
            return std::string();
        }

        return "mml1|mod=" + mod +
               "|reward=" + name +
               "|type=" + type +
               "|level=" + std::to_string( identity.level );
    }

    std::string StableRewardIdFactory::HashCanonicalKey( const std::string& canonicalKey )
    {
        // 256-bit SHA-256 truncated to 128 bits.
        return Sha256::HashString( canonicalKey ).substr( 0, 32 );
    }

    StableRewardId StableRewardIdFactory::Create( const RewardIdentity& identity,
                                                  std::string& error )
    {
        StableRewardId id;
        const std::string canonical = BuildCanonicalKey( identity, error );
        if( canonical.empty() )
        {
            return id;
        }
        id.m_CanonicalKey = canonical;
        id.m_Value = HashCanonicalKey( canonical );
        return id;
    }

    bool StableRewardIdFactory::Restore( const std::string& value,
                                         const std::string& canonicalKey,
                                         StableRewardId& out )
    {
        out = StableRewardId();
        if( value.size() != 32 || canonicalKey.empty() )
        {
            return false;
        }
        for ( std::size_t i = 0; i < value.size(); ++i )
        {
            const char c = value[ i ];
            if( !( ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' ) ) )
            {
                return false;
            }
        }
        if( HashCanonicalKey( canonicalKey ) != value )
        {
            return false;
        }
        out.m_Value = value;
        out.m_CanonicalKey = canonicalKey;
        return true;
    }

    StableRewardIdRegistry::StableRewardIdRegistry( Hasher hasher )
        : m_Hasher( hasher )
    {
    }

    StableRewardIdRegistry::InsertResult StableRewardIdRegistry::Insert(
        const RewardIdentity& identity,
        StableRewardId& out,
        std::string& error )
    {
        out = StableRewardId();
        const std::string canonical =
            StableRewardIdFactory::BuildCanonicalKey( identity, error );
        if( canonical.empty() )
        {
            return InsertResult::Invalid;
        }

        const std::map< std::string, std::size_t >::const_iterator byCanonical =
            m_ByCanonical.find( canonical );
        if( byCanonical != m_ByCanonical.end() )
        {
            out = m_Entries[ byCanonical->second ].id;
            error = "duplicate identity: " + canonical;
            return InsertResult::SameIdentity;
        }

        const std::string value = m_Hasher != NULL
            ? m_Hasher( canonical )
            : StableRewardIdFactory::HashCanonicalKey( canonical );
        if( value.empty() )
        {
            error = "empty identifier";
            return InsertResult::Invalid;
        }

        const std::map< std::string, std::size_t >::const_iterator byId =
            m_ById.find( value );
        if( byId != m_ById.end() )
        {
            error = "identifier collision: '" + canonical + "' and '" +
                    m_Entries[ byId->second ].id.GetCanonicalKey() +
                    "' both map to " + value;
            return InsertResult::Collision;
        }

        Entry entry;
        entry.identity = identity;
        entry.id.m_Value = value;
        entry.id.m_CanonicalKey = canonical;
        const std::size_t index = m_Entries.size();
        m_Entries.push_back( entry );
        m_ByCanonical[ canonical ] = index;
        m_ById[ value ] = index;

        out = entry.id;
        error.clear();
        return InsertResult::Added;
    }

    std::size_t StableRewardIdRegistry::Size() const
    {
        return m_Entries.size();
    }

    std::vector< StableRewardId > StableRewardIdRegistry::GetEntries() const
    {
        std::vector< StableRewardId > ids;
        ids.reserve( m_Entries.size() );
        for ( std::size_t i = 0; i < m_Entries.size(); ++i )
        {
            ids.push_back( m_Entries[ i ].id );
        }
        return ids;
    }
}
