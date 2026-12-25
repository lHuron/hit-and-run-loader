#ifndef MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_CONTROLLER_H
#define MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_CONTROLLER_H

//=============================================================================
// JointCompatibilityController (stage 6)
//
// Integration boundary between ModManager, the published VFS snapshot and the
// pure JointCompatibilityEvaluator. It owns no compatibility rules: it only
// captures a structural inventory/order signature, drives the asynchronous VFS
// refresh, and evaluates at most once per accepted update. No SDL dependency.
//=============================================================================

#include "JointCompatibility.h"
#include "../vfs/ModContentRegistry.h"

#include <memory>
#include <string>
#include <vector>

namespace MobileModLoader
{
    enum class JointCompatibilityState
    {
        Updating,
        Ready,
        Degraded
    };

    // Small read-only seam over ModContentRegistry so lifecycle tests can
    // drive pending/published/failed/external transitions deterministically.
    class IJointSnapshotSource
    {
    public:
        virtual ~IJointSnapshotSource() {}

        virtual unsigned long long BeginRefresh( ModManager& mods ) = 0;
        virtual bool PollRefresh( unsigned long long generation,
                                  RefreshResult& result ) = 0;
        virtual bool IsRefreshInProgress() const = 0;
        virtual PublishedSnapshotState GetPublishedSnapshotState() const = 0;
        virtual std::string GetLastBuildError() const = 0;
    };

    class ModContentRegistrySnapshotSource : public IJointSnapshotSource
    {
    public:
        explicit ModContentRegistrySnapshotSource(
            ModContentRegistry& registry );

        virtual unsigned long long BeginRefresh( ModManager& mods );
        virtual bool PollRefresh( unsigned long long generation,
                                  RefreshResult& result );
        virtual bool IsRefreshInProgress() const;
        virtual PublishedSnapshotState GetPublishedSnapshotState() const;
        virtual std::string GetLastBuildError() const;

    private:
        ModContentRegistry& m_Registry;
    };

    class JointCompatibilityController
    {
    public:
        JointCompatibilityController(
            ModManager& mods, IJointSnapshotSource& source,
            const HackRegistry& catalog = HackRegistry::GetInstance() );
        ~JointCompatibilityController();

        // Cheap to call every UI frame. It only invokes the evaluator when a
        // new structural inventory/snapshot combination is accepted.
        void Poll();

        JointCompatibilityState GetState() const;
        bool HasCurrentReport() const;

        // Valid only while HasCurrentReport() is true. During Updating the
        // previous report is kept privately but is never exposed as current.
        const JointCompatibilityReport* GetCurrentReport() const;

        // Re-evaluates the current accepted input in the active UI language
        // without refreshing the VFS snapshot or changing the report state.
        // No-op while no current report is exposed. Increments report revision.
        void ReevaluateCurrentReport();

        // Increments whenever a newly evaluated report becomes current.
        unsigned long long GetReportRevision() const;

        // Diagnostic/test counter: total calls to the pure evaluator.
        unsigned long long GetEvaluationCount() const;

        // VFS build error for the current Degraded state, or empty.
        std::string GetLastError() const;

    private:
        JointCompatibilityController( const JointCompatibilityController& );
        JointCompatibilityController& operator=(
            const JointCompatibilityController& );

        struct InventorySignature
        {
            std::vector< CompatibilityInputMod > installedMods;
            std::vector< std::string > orderedEnabledMods;
        };

        void RefreshSignatureIfNeeded( bool firstObservation );
        void StartOwnRefresh( const InventorySignature& signature );
        void AcceptReport( const InventorySignature& signature,
                           const std::shared_ptr< const VfsSnapshot >& snapshot,
                           const PublishedSnapshotState& sourceState,
                           const std::string& error );
        void RestoreCurrentReport();

        ModManager& m_Mods;
        IJointSnapshotSource& m_Source;
        JointCompatibilityEvaluator m_Evaluator;

        JointCompatibilityState m_State;
        JointCompatibilityReport m_Report;
        bool m_HasAcceptedReport;
        bool m_ReportCurrent;
        unsigned long long m_ReportRevision;
        unsigned long long m_EvaluationCount;
        std::string m_LastError;

        bool m_HaveSignals;
        unsigned long long m_SeenSettingsRevision;
        unsigned long long m_SeenScanGeneration;
        InventorySignature m_CurrentSignature;

        InventorySignature m_ReportSignature;
        std::shared_ptr< const VfsSnapshot > m_ReportSourceSnapshot;
        unsigned long long m_ReportSourceRevision;
        std::string m_ReportSourceError;

        bool m_HasOwnPending;
        unsigned long long m_OwnGeneration;
        InventorySignature m_PendingSignature;

        bool m_WaitingObserved;
        InventorySignature m_WaitingSignature;
    };
}

#endif // MOBILE_MOD_LOADER_JOINT_COMPATIBILITY_CONTROLLER_H
