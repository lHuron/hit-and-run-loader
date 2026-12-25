#include "CapabilityRegistry.h"

#include "util/PathUtils.h"

#include <algorithm>

namespace MobileModLoader
{
    namespace
    {
        CapabilityStatus LookupHack( const std::string& hack )
        {
            return HackRegistry::GetInstance().GetStatus( hack );
        }

        std::string Stem( const std::string& fileName )
        {
            const std::string lower = PathUtils::ToLowerAscii( fileName );
            const std::string suffix( ".lmlm" );
            if( lower.size() > suffix.size() &&
                lower.compare( lower.size() - suffix.size(), suffix.size(), suffix ) == 0 )
            {
                return lower.substr( 0, lower.size() - suffix.size() );
            }
            return lower;
        }

        bool SameName( const std::string& a, const std::string& b )
        {
            return PathUtils::ToLowerAscii( a ) == PathUtils::ToLowerAscii( b );
        }

        bool MatchesToken( const std::string& token, const ModDependency& dependency )
        {
            return SameName( token, dependency.fileName ) ||
                   SameName( token, Stem( dependency.fileName ) ) ||
                   ( !dependency.internalName.empty() &&
                     SameName( token, dependency.internalName ) );
        }

        bool DeclaresConflict( const std::vector< std::string >& tokens,
                               const ModDependency& target )
        {
            for( std::size_t i = 0; i < tokens.size(); ++i )
            {
                if( MatchesToken( tokens[ i ], target ) )
                {
                    return true;
                }
            }
            return false;
        }

        void SortUnique( std::vector< std::string >& values )
        {
            std::sort( values.begin(), values.end() );
            values.erase( std::unique( values.begin(), values.end() ), values.end() );
        }
    }

    CapabilityRegistry::CapabilityRegistry()
    {
    }

    const CapabilityRegistry& CapabilityRegistry::GetInstance()
    {
        static CapabilityRegistry instance;
        return instance;
    }

    CapabilityStatus CapabilityRegistry::GetHackStatus( const std::string& hack ) const
    {
        return LookupHack( hack );
    }

    CapabilityStatus CapabilityRegistry::GetRequiredModStatus( const std::string& mod ) const
    {
        // A RequiredMod may name a renderer/effect provided by the launcher.
        // Unless it matches a hack the port implements, it is unavailable.
        return LookupHack( mod );
    }

    bool CapabilityRegistry::HasUnsupportedHacks( const ModCapabilities& declared ) const
    {
        for( std::size_t i = 0; i < declared.requiredHacks.size(); ++i )
        {
            const CapabilityStatus status = GetHackStatus( declared.requiredHacks[ i ] );
            if( status != CapabilityStatus::Supported &&
                status != CapabilityStatus::NotApplicable )
            {
                return true;
            }
        }
        return false;
    }

    DependencyStatus CapabilityRegistry::GetDependencyStatus(
        const std::string& token,
        const std::vector< ModDependency >& installedMods,
        std::string& displayName ) const
    {
        displayName = token;
        for( std::size_t i = 0; i < installedMods.size(); ++i )
        {
            const ModDependency& dependency = installedMods[ i ];
            if( !MatchesToken( token, dependency ) )
            {
                continue;
            }
            displayName = dependency.fileName;
            if( !dependency.usable )
            {
                return DependencyStatus::Incompatible;
            }
            if( !dependency.enabled )
            {
                return DependencyStatus::Disabled;
            }
            if( !dependency.compatible )
            {
                return DependencyStatus::Incompatible;
            }
            return DependencyStatus::Satisfied;
        }

        // Not an installed mod: it may still be an enabled built-in
        // launcher hack/mod (for example LensFlare, required by FCM through
        // RequiredMod). It counts as satisfied while its toggle is on.
        const HackRegistry& hacks = HackRegistry::GetInstance();
        const HackRegistry::Entry* builtin = hacks.Find( token );
        if( builtin != NULL && builtin->builtin &&
            builtin->status != CapabilityStatus::Unsupported )
        {
            const bool enabled = ModManager::GetInstance().IsBuiltinHackEnabled(
                builtin->id, builtin->enabledByDefault );
            displayName = builtin->title.empty() ? builtin->id : builtin->title;
            return enabled ? DependencyStatus::Satisfied
                           : DependencyStatus::Disabled;
        }

        // Not an installed mod: it may still be a capability the port has.
        const CapabilityStatus status = GetRequiredModStatus( token );
        if( status == CapabilityStatus::Supported )
        {
            return DependencyStatus::Satisfied;
        }
        if( status == CapabilityStatus::NotApplicable )
        {
            return DependencyStatus::NotApplicable;
        }
        return DependencyStatus::Missing;
    }

    ModCompatibility CapabilityRegistry::Evaluate(
        const ModCapabilities& declared,
        const ModDependency& self,
        const std::vector< ModDependency >& installedMods,
        std::string& reason ) const
    {
        reason.clear();

        std::vector< std::string > unsupported;
        std::vector< std::string > partial;
        std::vector< std::string > notApplicable;
        std::vector< std::string > hackDependencies; // diagnostic only
        std::vector< std::string > dependencies;     // blocking (RequiredMod)
        std::vector< std::string > conflicts;

        const HackRegistry& hacks = HackRegistry::GetInstance();
        const HackResolution resolution = hacks.Resolve( declared.requiredHacks );
        for( std::size_t i = 0; i < resolution.requirements.size(); ++i )
        {
            const HackRequirement& requirement = resolution.requirements[ i ];
            if( requirement.direct )
            {
                if( requirement.status == CapabilityStatus::Unsupported )
                {
                    unsupported.push_back( requirement.declaredAs );
                }
                else if( requirement.status == CapabilityStatus::Partial )
                {
                    partial.push_back( requirement.declaredAs );
                }
                else if( requirement.status == CapabilityStatus::NotApplicable )
                {
                    std::string note = requirement.id;
                    const std::string why = hacks.GetReason( requirement.id );
                    if( !why.empty() )
                    {
                        note += " (" + why + ")";
                    }
                    notApplicable.push_back( note );
                }
            }
            else if( requirement.status != CapabilityStatus::Supported )
            {
                std::string note =
                    requirement.parent + " requiere " + requirement.id;
                if( requirement.status == CapabilityStatus::Unsupported )
                {
                    note += " (sin soporte)";
                }
                else if( requirement.status == CapabilityStatus::Partial )
                {
                    note += " (soporte limitado)";
                }
                else
                {
                    note += " (no aplica en Android)";
                }
                hackDependencies.push_back( note );
            }
        }
        for( std::size_t i = 0; i < resolution.cycles.size(); ++i )
        {
            hackDependencies.push_back( "ciclo: " + resolution.cycles[ i ] );
        }

        for( std::size_t i = 0; i < declared.requiredMods.size(); ++i )
        {
            std::string displayName;
            switch( GetDependencyStatus( declared.requiredMods[ i ], installedMods,
                                         displayName ) )
            {
            case DependencyStatus::Satisfied:
                break;
            case DependencyStatus::Missing:
                dependencies.push_back( "falta: " + declared.requiredMods[ i ] );
                break;
            case DependencyStatus::Disabled:
                dependencies.push_back( "deshabilitada: " + displayName );
                break;
            case DependencyStatus::Incompatible:
                dependencies.push_back( "incompatible: " + displayName );
                break;
            case DependencyStatus::NotApplicable:
            {
                std::string note = declared.requiredMods[ i ];
                const std::string why = hacks.GetReason( declared.requiredMods[ i ] );
                if( !why.empty() )
                {
                    note += " (" + why + ")";
                }
                notApplicable.push_back( note );
                break;
            }
            }
        }

        // Conflicts are active only while both mods are enabled, and are
        // detected in both directions (either side may declare them).
        for( std::size_t i = 0; i < installedMods.size(); ++i )
        {
            const ModDependency& other = installedMods[ i ];
            if( !other.usable || !other.enabled ||
                SameName( other.fileName, self.fileName ) )
            {
                continue;
            }
            if( DeclaresConflict( declared.conflictingMods, other ) ||
                DeclaresConflict( other.declaredConflicts, self ) )
            {
                conflicts.push_back( other.fileName );
            }
        }

        SortUnique( unsupported );
        SortUnique( partial );
        SortUnique( notApplicable );
        SortUnique( hackDependencies );
        SortUnique( dependencies );
        SortUnique( conflicts );

        std::string summary;
        const auto append = [ &summary ]( const char* label,
                                          const std::vector< std::string >& values ) {
            if( values.empty() )
            {
                return;
            }
            if( !summary.empty() )
            {
                summary += "; ";
            }
            summary += label;
            for( std::size_t i = 0; i < values.size(); ++i )
            {
                summary += ( i == 0 ? " " : ", " );
                summary += values[ i ];
            }
        };
        // Hack-to-hack dependencies are reported but do not block on their
        // own: the launcher auto-loads them and the port may still serve the
        // parent's data (for example CustomFiles without Lua).
        const bool blocking = !unsupported.empty() || !partial.empty() ||
                              !dependencies.empty() || !conflicts.empty();

        append( "sin soporte:", unsupported );
        append( "soporte limitado:", partial );
        append( "no aplica:", notApplicable );
        append( "dependencias de hacks:", hackDependencies );
        append( "dependencias:", dependencies );
        append( "conflictos:", conflicts );

        if( !blocking )
        {
            // Only platform notes (NotApplicable) or hack dependency notes.
            return ModCompatibility::Compatible;
        }
        reason = "PARCIAL: " + summary;
        return ModCompatibility::Partial;
    }

    bool CapabilityRegistry::IsRewardContentAvailable() const
    {
        // The reward manager now grows its inventory dynamically when
        // IncreasedRewardLimits is requested, and the UI consumers validate
        // their bounds instead of overflowing fixed arrays.
        return true;
    }

    bool CapabilityRegistry::IsCustomTextAvailable() const
    {
        return false;
    }

    bool CapabilityRegistry::IsResourceScriptsAvailable() const
    {
        return false;
    }

    const char* CapabilityRegistry::StatusName( CapabilityStatus status )
    {
        switch( status )
        {
        case CapabilityStatus::Supported:     return "supported";
        case CapabilityStatus::Partial:       return "partial";
        case CapabilityStatus::Unsupported:   return "unsupported";
        case CapabilityStatus::NotApplicable: return "not applicable";
        }
        return "unsupported";
    }

    const char* CapabilityRegistry::DependencyStatusName( DependencyStatus status )
    {
        switch( status )
        {
        case DependencyStatus::Satisfied:     return "satisfied";
        case DependencyStatus::Missing:       return "missing";
        case DependencyStatus::Disabled:      return "disabled";
        case DependencyStatus::Incompatible:  return "incompatible";
        case DependencyStatus::NotApplicable: return "not applicable";
        }
        return "missing";
    }
}
