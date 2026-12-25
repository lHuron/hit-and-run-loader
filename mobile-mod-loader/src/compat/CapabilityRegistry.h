#ifndef MOBILE_MOD_LOADER_CAPABILITY_REGISTRY_H
#define MOBILE_MOD_LOADER_CAPABILITY_REGISTRY_H

#include "MobileModLoader.h"
#include "HackRegistry.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    // How a RequiredMod token resolves against the installed mods.
    enum class DependencyStatus
    {
        Satisfied,
        Missing,
        Disabled,
        Incompatible,
        // The requirement has no meaning on this platform (for example
        // Direct3D9 on Android). Not the same as missing.
        NotApplicable
    };

    // One installed mod as seen by the dependency resolver.
    struct ModDependency
    {
        ModDependency()
            : enabled( false ), usable( false ), compatible( true )
        {
        }

        std::string fileName;     // as stored, e.g. "foo.lmlm"
        std::string internalName; // Meta.ini InternalName
        bool enabled;
        bool usable;              // the archive is valid
        bool compatible;          // base compatibility (unsupported hacks)
        std::vector< std::string > declaredConflicts;
    };

    // Answers what the current build can honor from a mod's Meta.ini and
    // gates content that would be unsafe to mount.
    class CapabilityRegistry
    {
    public:
        static const CapabilityRegistry& GetInstance();

        CapabilityStatus GetHackStatus( const std::string& hack ) const;
        CapabilityStatus GetRequiredModStatus( const std::string& mod ) const;

        // True when at least one declared hack is not fully supported. Used
        // as the base compatibility of a mod that others may depend on.
        bool HasUnsupportedHacks( const ModCapabilities& declared ) const;

        // Resolves a RequiredMod token against installed mods first and the
        // capability table second. `displayName` is the matched mod name.
        DependencyStatus GetDependencyStatus(
            const std::string& token,
            const std::vector< ModDependency >& installedMods,
            std::string& displayName ) const;

        // Full evaluation: RequiredHack, RequiredMod and active conflicts.
        // Returns the overall compatibility and fills `reason` when partial.
        ModCompatibility Evaluate( const ModCapabilities& declared,
                                    const ModDependency& self,
                                    const std::vector< ModDependency >& installedMods,
                                    std::string& reason ) const;

        // Content gates. Each one is false until the corresponding feature is
        // implemented and validated.
        bool IsRewardContentAvailable() const;
        bool IsCustomTextAvailable() const;
        bool IsResourceScriptsAvailable() const;

        static const char* StatusName( CapabilityStatus status );
        static const char* DependencyStatusName( DependencyStatus status );

    private:
        CapabilityRegistry();
    };
}

#endif // MOBILE_MOD_LOADER_CAPABILITY_REGISTRY_H
