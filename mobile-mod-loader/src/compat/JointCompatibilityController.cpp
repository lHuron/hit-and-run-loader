#include "JointCompatibilityController.h"

#include "../Localization.h"
#include "../util/PathUtils.h"

#include <algorithm>
#include <map>

namespace MobileModLoader
{
    namespace
    {
        bool SameStringInsensitive( const std::string& a, const std::string& b )
        {
            return PathUtils::ToLowerAscii( a ) == PathUtils::ToLowerAscii( b );
        }

        bool SameSetting( const ModSettingDefinition& a,
                          const ModSettingDefinition& b )
        {
            return a.name == b.name && a.type == b.type &&
                   a.title == b.title && a.defaultValue == b.defaultValue &&
                   a.options == b.options;
        }

        bool SameMetadata( const ModMetadata& a, const ModMetadata& b )
        {
            if( a.name != b.name || a.author != b.author ||
                a.version != b.version || a.description != b.description ||
                a.internalName != b.internalName ||
                a.commandLine != b.commandLine ||
                a.declarations.size() != b.declarations.size() ||
                a.settings.size() != b.settings.size() )
            {
                return false;
            }
            for( std::size_t i = 0; i < a.declarations.size(); ++i )
            {
                const ModDeclaration& da = a.declarations[ i ];
                const ModDeclaration& db = b.declarations[ i ];
                if( da.kind != db.kind || da.value != db.value ||
                    da.section != db.section ||
                    da.sectionIndex != db.sectionIndex )
                {
                    return false;
                }
            }
            // Settings are not consumed by CompatibilityEngine, but they are
            // part of the structural input copied through ModMetadata.
            for( std::size_t i = 0; i < a.settings.size(); ++i )
            {
                if( !SameSetting( a.settings[ i ], b.settings[ i ] ) )
                {
                    return false;
                }
            }
            return true;
        }

        bool SameInputMod( const CompatibilityInputMod& a,
                           const CompatibilityInputMod& b )
        {
            return a.fileName == b.fileName && a.enabled == b.enabled &&
                   a.valid == b.valid && SameMetadata( a.metadata, b.metadata );
        }

        bool InputLess( const CompatibilityInputMod& a,
                        const CompatibilityInputMod& b )
        {
            const std::string lowerA = PathUtils::ToLowerAscii( a.fileName );
            const std::string lowerB = PathUtils::ToLowerAscii( b.fileName );
            if( lowerA != lowerB )
            {
                return lowerA < lowerB;
            }
            if( a.fileName != b.fileName )
            {
                return a.fileName < b.fileName;
            }
            if( a.valid != b.valid )
            {
                return a.valid < b.valid;
            }
            if( a.enabled != b.enabled )
            {
                return a.enabled < b.enabled;
            }
            const ModMetadata& ma = a.metadata;
            const ModMetadata& mb = b.metadata;
            if( ma.internalName != mb.internalName )
            {
                return ma.internalName < mb.internalName;
            }
            if( ma.name != mb.name )
            {
                return ma.name < mb.name;
            }
            if( ma.author != mb.author )
            {
                return ma.author < mb.author;
            }
            if( ma.version != mb.version )
            {
                return ma.version < mb.version;
            }
            if( ma.description != mb.description )
            {
                return ma.description < mb.description;
            }
            if( ma.commandLine != mb.commandLine )
            {
                return ma.commandLine < mb.commandLine;
            }
            if( ma.declarations.size() != mb.declarations.size() )
            {
                return ma.declarations.size() < mb.declarations.size();
            }
            for( std::size_t i = 0; i < ma.declarations.size(); ++i )
            {
                const ModDeclaration& da = ma.declarations[ i ];
                const ModDeclaration& db = mb.declarations[ i ];
                if( da.kind != db.kind )
                {
                    return static_cast< int >( da.kind ) <
                           static_cast< int >( db.kind );
                }
                if( da.value != db.value )
                {
                    return da.value < db.value;
                }
                if( da.section != db.section )
                {
                    return da.section < db.section;
                }
                if( da.sectionIndex != db.sectionIndex )
                {
                    return da.sectionIndex < db.sectionIndex;
                }
            }
            if( ma.settings.size() != mb.settings.size() )
            {
                return ma.settings.size() < mb.settings.size();
            }
            for( std::size_t i = 0; i < ma.settings.size(); ++i )
            {
                const ModSettingDefinition& sa = ma.settings[ i ];
                const ModSettingDefinition& sb = mb.settings[ i ];
                if( sa.name != sb.name )
                {
                    return sa.name < sb.name;
                }
                if( sa.type != sb.type )
                {
                    return sa.type < sb.type;
                }
                if( sa.title != sb.title )
                {
                    return sa.title < sb.title;
                }
                if( sa.defaultValue != sb.defaultValue )
                {
                    return sa.defaultValue < sb.defaultValue;
                }
                if( sa.options != sb.options )
                {
                    return sa.options < sb.options;
                }
            }
            return false;
        }

        bool SameInstalled( const std::vector< CompatibilityInputMod >& a,
                            const std::vector< CompatibilityInputMod >& b )
        {
            if( a.size() != b.size() )
            {
                return false;
            }
            for( std::size_t i = 0; i < a.size(); ++i )
            {
                if( !SameInputMod( a[ i ], b[ i ] ) )
                {
                    return false;
                }
            }
            return true;
        }

        void BuildEnabledOrder( const ModManager& mods,
                                std::vector< std::string >& out )
        {
            out.clear();
            const std::vector< ModInfo >& validMods = mods.GetMods();
            const std::vector< std::string > effective =
                mods.GetEffectiveLoadOrder();

            for( std::size_t e = 0; e < effective.size(); ++e )
            {
                for( std::size_t i = 0; i < validMods.size(); ++i )
                {
                    const ModInfo& info = validMods[ i ];
                    if( info.valid && info.enabled &&
                        SameStringInsensitive( info.fileName, effective[ e ] ) )
                    {
                        const std::string lower =
                            PathUtils::ToLowerAscii( info.fileName );
                        if( std::find( out.begin(), out.end(), lower ) ==
                            out.end() )
                        {
                            out.push_back( lower );
                        }
                        break;
                    }
                }
            }

            // Defensive parity with ModContentRegistry's capture: an enabled
            // valid mod missing from the effective order still contributes.
            for( std::size_t i = 0; i < validMods.size(); ++i )
            {
                const ModInfo& info = validMods[ i ];
                if( !info.valid || !info.enabled )
                {
                    continue;
                }
                const std::string lower =
                    PathUtils::ToLowerAscii( info.fileName );
                if( std::find( out.begin(), out.end(), lower ) == out.end() )
                {
                    out.push_back( lower );
                }
            }
        }
    }

    ModContentRegistrySnapshotSource::ModContentRegistrySnapshotSource(
        ModContentRegistry& registry )
        : m_Registry( registry )
    {
    }

    unsigned long long ModContentRegistrySnapshotSource::BeginRefresh(
        ModManager& mods )
    {
        return m_Registry.BeginRefresh( mods );
    }

    bool ModContentRegistrySnapshotSource::PollRefresh(
        unsigned long long generation, RefreshResult& result )
    {
        return m_Registry.PollRefresh( generation, result );
    }

    bool ModContentRegistrySnapshotSource::IsRefreshInProgress() const
    {
        return m_Registry.IsRefreshInProgress();
    }

    PublishedSnapshotState
    ModContentRegistrySnapshotSource::GetPublishedSnapshotState() const
    {
        return m_Registry.GetPublishedSnapshotState();
    }

    std::string ModContentRegistrySnapshotSource::GetLastBuildError() const
    {
        return m_Registry.GetLastBuildError();
    }

    JointCompatibilityController::JointCompatibilityController(
        ModManager& mods, IJointSnapshotSource& source,
        const HackRegistry& catalog )
        : m_Mods( mods ),
          m_Source( source ),
          m_Evaluator( catalog ),
          m_State( JointCompatibilityState::Updating ),
          m_HasAcceptedReport( false ),
          m_ReportCurrent( false ),
          m_ReportRevision( 0 ),
          m_EvaluationCount( 0 ),
          m_HaveSignals( false ),
          m_SeenSettingsRevision( 0 ),
          m_SeenScanGeneration( 0 ),
          m_ReportSourceRevision( 0 ),
          m_HasOwnPending( false ),
          m_OwnGeneration( 0 ),
          m_WaitingObserved( false )
    {
    }

    JointCompatibilityController::~JointCompatibilityController()
    {
    }

    JointCompatibilityState JointCompatibilityController::GetState() const
    {
        return m_State;
    }

    bool JointCompatibilityController::HasCurrentReport() const
    {
        return m_HasAcceptedReport && m_ReportCurrent &&
               m_State != JointCompatibilityState::Updating;
    }

    const JointCompatibilityReport*
    JointCompatibilityController::GetCurrentReport() const
    {
        return HasCurrentReport() ? &m_Report : NULL;
    }

    unsigned long long
    JointCompatibilityController::GetReportRevision() const
    {
        return m_ReportRevision;
    }

    unsigned long long
    JointCompatibilityController::GetEvaluationCount() const
    {
        return m_EvaluationCount;
    }

    std::string JointCompatibilityController::GetLastError() const
    {
        return m_LastError;
    }

    void JointCompatibilityController::RefreshSignatureIfNeeded(
        bool firstObservation )
    {
        const unsigned long long settingsRevision =
            m_Mods.GetSettingsRevision();
        const unsigned long long scanGeneration =
            m_Mods.GetScanGeneration();

        if( !firstObservation &&
            settingsRevision == m_SeenSettingsRevision &&
            scanGeneration == m_SeenScanGeneration )
        {
            return;
        }

        InventorySignature signature;
        const std::vector< ModInfo >& validMods = m_Mods.GetMods();
        const std::vector< ModInfo >& invalidMods = m_Mods.GetInvalidMods();
        signature.installedMods.reserve( validMods.size() +
                                         invalidMods.size() );
        for( std::size_t i = 0; i < validMods.size(); ++i )
        {
            const ModInfo& info = validMods[ i ];
            CompatibilityInputMod input;
            input.fileName = info.fileName;
            input.enabled = info.enabled;
            input.valid = true;
            input.metadata = info.metadata;
            signature.installedMods.push_back( input );
        }
        for( std::size_t i = 0; i < invalidMods.size(); ++i )
        {
            const ModInfo& info = invalidMods[ i ];
            CompatibilityInputMod input;
            input.fileName = info.fileName;
            input.enabled = false;
            input.valid = false;
            input.metadata = info.metadata;
            signature.installedMods.push_back( input );
        }
        std::sort( signature.installedMods.begin(),
                   signature.installedMods.end(), InputLess );
        BuildEnabledOrder( m_Mods, signature.orderedEnabledMods );

        m_CurrentSignature = signature;
        m_SeenSettingsRevision = settingsRevision;
        m_SeenScanGeneration = scanGeneration;
        m_HaveSignals = true;
    }

    void JointCompatibilityController::StartOwnRefresh(
        const InventorySignature& signature )
    {
        m_HasOwnPending = true;
        m_WaitingObserved = false;
        m_OwnGeneration = m_Source.BeginRefresh( m_Mods );
        m_PendingSignature = signature;
        m_ReportCurrent = false;
        m_State = JointCompatibilityState::Updating;
    }

    void JointCompatibilityController::AcceptReport(
        const InventorySignature& signature,
        const std::shared_ptr< const VfsSnapshot >& snapshot,
        const PublishedSnapshotState& sourceState,
        const std::string& error )
    {
        JointCompatibilityInput input;
        input.installedMods = signature.installedMods;
        input.snapshot = snapshot;

        m_Report = m_Evaluator.Evaluate( input );
        ++m_EvaluationCount;
        ++m_ReportRevision;

        m_ReportSignature = signature;
        m_ReportSourceSnapshot = sourceState.snapshot;
        m_ReportSourceRevision = sourceState.contentRevision;
        m_ReportSourceError = m_Source.GetLastBuildError();
        m_HasAcceptedReport = true;
        m_ReportCurrent = true;
        m_HasOwnPending = false;
        m_OwnGeneration = 0;
        m_WaitingObserved = false;
        if( snapshot )
        {
            m_LastError.clear();
            m_State = JointCompatibilityState::Ready;
        }
        else
        {
            m_LastError = error.empty()
                ? Localization::Pick(
                    "Snapshot VFS no disponible.",
                    "VFS snapshot unavailable.",
                    "Instantané VFS indisponible.",
                    "Snapshot VFS indisponível.",
                    "VFS-Snapshot nicht verfügbar." )
                : error;
            m_State = JointCompatibilityState::Degraded;
        }
    }

    void JointCompatibilityController::ReevaluateCurrentReport()
    {
        if( !HasCurrentReport() )
        {
            return;
        }
        JointCompatibilityInput input;
        input.installedMods = m_ReportSignature.installedMods;
        input.snapshot = m_ReportSourceSnapshot;
        m_Report = m_Evaluator.Evaluate( input );
        ++m_EvaluationCount;
        ++m_ReportRevision;
    }

    void JointCompatibilityController::RestoreCurrentReport()
    {
        m_ReportCurrent = true;
        m_HasOwnPending = false;
        m_OwnGeneration = 0;
        m_WaitingObserved = false;
        if( m_Report.snapshot )
        {
            m_State = JointCompatibilityState::Ready;
            m_LastError.clear();
        }
        else
        {
            m_State = JointCompatibilityState::Degraded;
        }
    }

    void JointCompatibilityController::Poll()
    {
        const bool firstObservation = !m_HaveSignals;
        const unsigned long long settingsRevision =
            m_Mods.GetSettingsRevision();
        const unsigned long long scanGeneration =
            m_Mods.GetScanGeneration();
        const bool scanChanged =
            !firstObservation && scanGeneration != m_SeenScanGeneration;
        const bool signalsDirty =
            firstObservation || scanChanged ||
            settingsRevision != m_SeenSettingsRevision;

        if( signalsDirty )
        {
            RefreshSignatureIfNeeded( firstObservation );
        }

        const InventorySignature& current = m_CurrentSignature;
        const bool signatureChangedFromReport =
            !m_HasAcceptedReport ||
            !SameInstalled( current.installedMods,
                            m_ReportSignature.installedMods ) ||
            current.orderedEnabledMods !=
                m_ReportSignature.orderedEnabledMods;

        if( m_HasOwnPending )
        {
            // A new inventory/order or an explicit rescan supersedes the
            // in-flight request without evaluating its result.
            if( scanChanged ||
                ( signalsDirty &&
                  !SameInstalled( current.installedMods,
                                  m_PendingSignature.installedMods ) ) ||
                ( signalsDirty &&
                  current.orderedEnabledMods !=
                      m_PendingSignature.orderedEnabledMods ) )
            {
                StartOwnRefresh( current );
                return;
            }

            RefreshResult result = RefreshResult::Stale;
            if( !m_Source.PollRefresh( m_OwnGeneration, result ) )
            {
                m_State = JointCompatibilityState::Updating;
                m_ReportCurrent = false;
                return;
            }
            if( result == RefreshResult::Stale )
            {
                StartOwnRefresh( current );
                return;
            }

            // Defensive: even if a caller mutated ModManager without bumping
            // a revision, never pair the captured build with another state.
            if( !SameInstalled( current.installedMods,
                                m_PendingSignature.installedMods ) ||
                current.orderedEnabledMods !=
                    m_PendingSignature.orderedEnabledMods )
            {
                StartOwnRefresh( current );
                return;
            }

            const PublishedSnapshotState sourceState =
                m_Source.GetPublishedSnapshotState();
            if( result == RefreshResult::BuildFailed )
            {
                std::string error = m_Source.GetLastBuildError();
                if( error.empty() )
                {
                    error = Localization::Pick(
                        "No se pudo construir el snapshot VFS.",
                        "Could not build the VFS snapshot.",
                        "Impossible de construire l'instantané VFS.",
                        "Não foi possível construir o snapshot VFS.",
                        "Der VFS-Snapshot konnte nicht erstellt werden." );
                }
                AcceptReport( current, std::shared_ptr< const VfsSnapshot >(),
                              sourceState, error );
                return;
            }

            if( !sourceState.snapshot )
            {
                std::string error = m_Source.GetLastBuildError();
                if( error.empty() )
                {
                    error = Localization::Pick(
                        "Snapshot VFS no disponible.",
                        "VFS snapshot unavailable.",
                        "Instantané VFS indisponible.",
                        "Snapshot VFS indisponível.",
                        "VFS-Snapshot nicht verfügbar." );
                }
                AcceptReport( current, std::shared_ptr< const VfsSnapshot >(),
                              sourceState, error );
                return;
            }

            // Unchanged content with the exact same inputs/order/snapshot is
            // not a new diagnostic state; reuse the report.
            if( m_HasAcceptedReport &&
                !signatureChangedFromReport &&
                m_ReportSourceSnapshot.get() ==
                    sourceState.snapshot.get() &&
                m_ReportSourceRevision == sourceState.contentRevision &&
                m_Report.snapshot.get() == sourceState.snapshot.get() &&
                m_LastError.empty() )
            {
                RestoreCurrentReport();
                return;
            }

            AcceptReport( current, sourceState.snapshot, sourceState,
                          std::string() );
            return;
        }

        if( m_WaitingObserved )
        {
            if( scanChanged ||
                ( signalsDirty &&
                  !SameInstalled( current.installedMods,
                                  m_WaitingSignature.installedMods ) ) ||
                ( signalsDirty &&
                  current.orderedEnabledMods !=
                      m_WaitingSignature.orderedEnabledMods ) )
            {
                StartOwnRefresh( current );
                return;
            }

            if( m_Source.IsRefreshInProgress() )
            {
                m_State = JointCompatibilityState::Updating;
                m_ReportCurrent = false;
                return;
            }

            const PublishedSnapshotState sourceState =
                m_Source.GetPublishedSnapshotState();
            const std::string error = m_Source.GetLastBuildError();
            if( !error.empty() )
            {
                AcceptReport( current, std::shared_ptr< const VfsSnapshot >(),
                              sourceState, error );
                return;
            }

            if( m_HasAcceptedReport &&
                !signatureChangedFromReport &&
                m_ReportSourceSnapshot.get() ==
                    sourceState.snapshot.get() &&
                m_ReportSourceRevision == sourceState.contentRevision &&
                m_Report.snapshot.get() == sourceState.snapshot.get() &&
                m_LastError.empty() )
            {
                RestoreCurrentReport();
                return;
            }

            if( sourceState.snapshot )
            {
                AcceptReport( current, sourceState.snapshot, sourceState,
                              std::string() );
            }
            else
            {
                AcceptReport( current,
                              std::shared_ptr< const VfsSnapshot >(),
                              sourceState, std::string() );
            }
            return;
        }

        if( !m_HasAcceptedReport )
        {
            if( m_Source.IsRefreshInProgress() )
            {
                m_WaitingObserved = true;
                m_WaitingSignature = current;
                m_ReportCurrent = false;
                m_State = JointCompatibilityState::Updating;
                return;
            }

            const PublishedSnapshotState sourceState =
                m_Source.GetPublishedSnapshotState();
            const std::string error = m_Source.GetLastBuildError();
            if( !error.empty() )
            {
                AcceptReport( current, std::shared_ptr< const VfsSnapshot >(),
                              sourceState, error );
            }
            else if( sourceState.snapshot )
            {
                AcceptReport( current, sourceState.snapshot, sourceState,
                              std::string() );
            }
            else
            {
                AcceptReport( current,
                              std::shared_ptr< const VfsSnapshot >(),
                              sourceState, std::string() );
            }
            return;
        }

        // An explicit rescan must rebuild even when file contents changed
        // without changing the structural inventory signature.
        if( scanChanged || signatureChangedFromReport )
        {
            StartOwnRefresh( current );
            return;
        }

        if( m_Source.IsRefreshInProgress() )
        {
            m_WaitingObserved = true;
            m_WaitingSignature = current;
            m_ReportCurrent = false;
            m_State = JointCompatibilityState::Updating;
            return;
        }

        const PublishedSnapshotState sourceState =
            m_Source.GetPublishedSnapshotState();
        const std::string error = m_Source.GetLastBuildError();
        const bool sourceChanged =
            m_ReportSourceSnapshot.get() != sourceState.snapshot.get() ||
            m_ReportSourceRevision != sourceState.contentRevision ||
            error != m_ReportSourceError;

        if( sourceChanged )
        {
            if( !error.empty() )
            {
                AcceptReport( current, std::shared_ptr< const VfsSnapshot >(),
                              sourceState, error );
            }
            else if( sourceState.snapshot )
            {
                AcceptReport( current, sourceState.snapshot, sourceState,
                              std::string() );
            }
            else
            {
                AcceptReport( current,
                              std::shared_ptr< const VfsSnapshot >(),
                              sourceState, std::string() );
            }
            return;
        }

        // No structural, content or activity change: restore the current flag
        // without invoking the evaluator (steady-state Poll is zero-cost in
        // evaluator terms).
        RestoreCurrentReport();
    }
}
