#ifndef MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_H
#define MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_H

//=============================================================================
// JointCompatibility (stage 5)
//
// Pure evaluation layer that combines the stage 3 CompatibilityReport with
// the published VFS snapshot and the typed content facts loaded by stage 4.
// It never reads files, consults ModManager/ModContentRegistry, mutates the
// snapshot or executes mounting/activation actions.
//
// Original CompatibilityDiagnostic and ContentFinding entries are never
// copied into parallel lists: assessments and collisions reference them by
// index. Joint collisions only describe facts introduced by the joint view
// (shared mounted paths, shared root hack/text files and per-mod namespaces).
//=============================================================================

#include "CompatibilityEngine.h"
#include "../vfs/VfsSnapshot.h"

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // Sentinel used for indices that do not point at an element.
    const std::size_t kJointNoIndex = static_cast< std::size_t >( -1 );

    enum class JointModState
    {
        ValidEnabled,
        ValidDisabled,
        Invalid
    };

    enum class JointCollisionSurface
    {
        VfsMountedPath,
        RootHackConfig,
        CustomTextFile,
        PerModNamespace
    };

    enum class JointCollisionClass
    {
        Coexisting,
        Mergeable,
        PriorityReplacement,
        PotentialIncompatibility,
        Undetermined
    };

    enum class JointCollisionReason
    {
        PerModNamespace,
        SameModSourcePrecedence,
        LoadOrderOverride,
        AdditiveHackConfiguration,
        CustomTextKeyOverride,
        ComposedRewardScript,
        RewardCompositionNotPublished,
        SharedRootHackWithoutMergeContract,
        UnclassifiedVfsPath
    };

    enum class JointResolutionOutcome
    {
        PriorityWinner,
        MergedByKey,
        Composed,
        Suppressed,
        PerModNamespace
    };

    enum class JointParticipantRole
    {
        Winner,
        Shadowed,
        CoexistingProvider
    };

    struct JointCompatibilityInput
    {
        // All installed mods: valid enabled, valid disabled and invalid/
        // protected. Build it from ModManager::GetMods() plus
        // ModManager::GetInvalidMods() in the caller.
        std::vector< CompatibilityInputMod > installedMods;

        // Current published snapshot, or null when none exists yet.
        std::shared_ptr< const VfsSnapshot > snapshot;
    };

    struct JointModAssessment
    {
        JointModAssessment()
            : state( JointModState::Invalid ),
              compatibilityModIndex( kJointNoIndex ),
              inSnapshot( false ),
              contentIndex( kJointNoIndex )
        {
        }

        std::string fileName;
        JointModState state;

        // Index in JointCompatibilityReport::compatibility.mods.
        std::size_t compatibilityModIndex;

        // Real correspondence with the snapshot supplied to Evaluate().
        bool inSnapshot;
        // Index in snapshot->GetContents() (or kJointNoIndex).
        std::size_t contentIndex;
    };

    struct JointParticipant
    {
        JointParticipant()
            : modIndex( kJointNoIndex ),
              contentIndex( kJointNoIndex ),
              role( JointParticipantRole::CoexistingProvider )
        {
        }

        std::string modFileName;
        // Index in JointCompatibilityReport::mods (or kJointNoIndex).
        std::size_t modIndex;
        // Index in snapshot->GetContents() (or kJointNoIndex).
        std::size_t contentIndex;
        std::string archiveEntryPath;
        JointParticipantRole role;
    };

    struct JointCollision
    {
        JointCollision()
            : surface( JointCollisionSurface::VfsMountedPath ),
              classification( JointCollisionClass::Undetermined ),
              reason( JointCollisionReason::UnclassifiedVfsPath ),
              resolution( JointResolutionOutcome::PriorityWinner ),
              severity( DiagnosticSeverity::Warning ),
              hasVfsConflict( false ),
              vfsConflictIndex( kJointNoIndex )
        {
        }

        JointCollisionSurface surface;
        std::string path; // virtual path or logical shared file name
        JointCollisionClass classification;
        JointCollisionReason reason;
        JointResolutionOutcome resolution;
        DiagnosticSeverity severity;
        // Explanation of the classification rule, not a copy of an existing
        // diagnostic/finding message.
        std::string rationale;
        std::vector< JointParticipant > participants;

        // Reference to the original VfsConflict when the collision comes
        // from snapshot->GetConflicts().
        bool hasVfsConflict;
        std::size_t vfsConflictIndex;
    };

    enum class JointConsistencyCode
    {
        DuplicateInstalledIdentity,
        DuplicateSnapshotIdentity,
        EnabledValidModMissingFromSnapshot,
        SnapshotContentWithoutEnabledValidMod
    };

    struct JointConsistencyFinding
    {
        JointConsistencyFinding()
            : code( JointConsistencyCode::DuplicateInstalledIdentity ),
              severity( DiagnosticSeverity::Warning )
        {
        }

        JointConsistencyCode code;
        DiagnosticSeverity severity;
        std::string fileName;
        std::string message;
    };

    struct JointCompatibilityReport
    {
        // Installed mods in canonical order.
        std::vector< JointModAssessment > mods;

        // Result of running CompatibilityEngine once. Original diagnostics
        // stay only here.
        CompatibilityReport compatibility;

        // Shared-path classifications. Original VfsConflict entries remain
        // in snapshot->GetConflicts(); ContentFinding entries remain in
        // snapshot->GetContents()[contentIndex].findings.
        std::vector< JointCollision > collisions;

        // Inventory/snapshot consistency diagnostics, sorted canonically.
        std::vector< JointConsistencyFinding > consistency;

        // Keeps the immutable input snapshot alive for index-based access.
        std::shared_ptr< const VfsSnapshot > snapshot;
    };

    class JointCompatibilityEvaluator
    {
    public:
        explicit JointCompatibilityEvaluator( const HackRegistry& catalog );

        JointCompatibilityReport Evaluate(
            const JointCompatibilityInput& input ) const;

    private:
        const HackRegistry& m_Catalog;
    };
}

#endif // MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_H
