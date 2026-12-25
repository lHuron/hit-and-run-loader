#ifndef MOBILE_MOD_LOADER_COMPATIBILITY_ENGINE_H
#define MOBILE_MOD_LOADER_COMPATIBILITY_ENGINE_H

//=============================================================================
// CompatibilityEngine (stage 3)
//
// Pure, host-testable analysis of typed ModDeclaration values and the canonical
// HackRegistry. It reads a caller-provided input snapshot and returns
// structured diagnostics. It never touches files, preferences, the VFS, the
// loader UI, ModManager state or activation decisions.
//=============================================================================

#include "MobileModLoader.h"
#include "HackRegistry.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    enum class DiagnosticSeverity
    {
        Info,
        Warning,
        Error
    };

    enum class DiagnosticCode
    {
        RequirementSatisfied,
        RequirementPartiallySatisfied,
        RequirementUnavailable,
        RequirementNotApplicable,
        RequirementMissing,
        RequirementDisabled,
        RequirementUnusable,
        RequirementAmbiguous,
        OptionalRequirementMissing,
        DependencyCycle,
        ModConflict,
        HackConflict,
        ConflictReferenceMissing,
        ConflictReferenceAmbiguous
    };

    // One structured result. `sourceMod` is the mod report being evaluated,
    // `declaringMod` is the mod whose Meta.ini supplied the declaration and
    // `relatedMod`/`relatedHack` identify the resolved target when there is
    // one. `path` carries direct/transitive chains and cycle descriptions.
    struct CompatibilityDiagnostic
    {
        CompatibilityDiagnostic()
            : code( DiagnosticCode::RequirementSatisfied ),
              severity( DiagnosticSeverity::Info ),
              hasDeclaration( false ),
              optional( false ),
              depth( 0 )
        {
        }

        DiagnosticCode code;
        DiagnosticSeverity severity;
        std::string sourceMod;
        std::string declaringMod;
        std::string relatedMod;
        std::string relatedHack;
        // Original declaration that produced this result, when available.
        bool hasDeclaration;
        ModDeclaration declaration;
        bool optional;
        unsigned int depth;
        std::string path;
        std::vector< std::string > relatedMods; // ambiguity candidates or cycle members
        std::string message;
    };

    struct ModCompatibilityReport
    {
        std::string fileName;
        std::vector< CompatibilityDiagnostic > diagnostics;

        bool HasCode( DiagnosticCode code ) const;
        bool HasSeverity( DiagnosticSeverity severity ) const;
    };

    struct CompatibilityReport
    {
        std::vector< ModCompatibilityReport > mods;

        const ModCompatibilityReport* Find( const std::string& fileName ) const;
        bool HasCode( DiagnosticCode code ) const;
        bool HasSeverity( DiagnosticSeverity severity ) const;
    };

    // Explicit input instead of reading ModManager state. The engine copies no
    // state back into the caller.
    struct CompatibilityInputMod
    {
        CompatibilityInputMod()
            : enabled( false ), valid( true )
        {
        }

        std::string fileName;
        bool enabled;
        bool valid;
        ModMetadata metadata;
    };

    class CompatibilityEngine
    {
    public:
        explicit CompatibilityEngine(
            const HackRegistry& catalog = HackRegistry::GetInstance() );

        CompatibilityReport Evaluate(
            const std::vector< CompatibilityInputMod >& mods ) const;

        // Convenience bridge for callers that already hold scanned ModInfo.
        CompatibilityReport Evaluate(
            const std::vector< ModInfo >& mods ) const;

    private:
        const HackRegistry& m_Catalog;
    };
}

#endif // MOBILE_MOD_LOADER_COMPATIBILITY_ENGINE_H
