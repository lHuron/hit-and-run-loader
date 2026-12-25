#include "CompatibilityViewModel.h"

#include "../Localization.h"
#include "../util/PathUtils.h"

#include <set>
#include <sstream>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            std::string Lower( const std::string& value )
            {
                return PathUtils::ToLowerAscii( value );
            }

            bool SameName( const std::string& a, const std::string& b )
            {
                return Lower( a ) == Lower( b );
            }

            CompatibilityTone SeverityTone( DiagnosticSeverity severity )
            {
                switch( severity )
                {
                case DiagnosticSeverity::Error:   return CompatibilityTone::Error;
                case DiagnosticSeverity::Warning: return CompatibilityTone::Warning;
                case DiagnosticSeverity::Info:
                default:                          return CompatibilityTone::Info;
                }
            }

            CompatibilityTone ContentSeverityTone(
                ContentFindingSeverity severity )
            {
                switch( severity )
                {
                case ContentFindingSeverity::Error:
                    return CompatibilityTone::Error;
                case ContentFindingSeverity::Warning:
                    return CompatibilityTone::Warning;
                case ContentFindingSeverity::Info:
                default:
                    return CompatibilityTone::Info;
                }
            }

            CompatibilityTone CollisionTone( const JointCollision& collision )
            {
                switch( collision.classification )
                {
                case JointCollisionClass::Coexisting:
                    return CompatibilityTone::Coexisting;
                case JointCollisionClass::Mergeable:
                    return CompatibilityTone::Mergeable;
                case JointCollisionClass::PriorityReplacement:
                    return CompatibilityTone::Replacement;
                case JointCollisionClass::Undetermined:
                    return CompatibilityTone::Undetermined;
                case JointCollisionClass::PotentialIncompatibility:
                    return collision.severity == DiagnosticSeverity::Error
                        ? CompatibilityTone::Error : CompatibilityTone::Warning;
                default:
                    return CompatibilityTone::Warning;
                }
            }

            CompatibilityTone ParticipantTone( JointParticipantRole role )
            {
                switch( role )
                {
                case JointParticipantRole::Winner:
                    return CompatibilityTone::Replacement;
                case JointParticipantRole::CoexistingProvider:
                    return CompatibilityTone::Coexisting;
                case JointParticipantRole::Shadowed:
                default:
                    return CompatibilityTone::Neutral;
                }
            }

            std::string DiagnosticTitle(
                const CompatibilityDiagnostic& diagnostic )
            {
                std::string title = Localization::FromSpanish( "DIAGNOSTICO" );
                switch( diagnostic.code )
                {
                case DiagnosticCode::RequirementSatisfied:
                    title = Localization::FromSpanish( "REQUISITO CUMPLIDO" ); break;
                case DiagnosticCode::RequirementPartiallySatisfied:
                    title = Localization::FromSpanish( "REQUISITO PARCIALMENTE CUMPLIDO" ); break;
                case DiagnosticCode::RequirementUnavailable:
                    title = Localization::FromSpanish( "REQUISITO NO DISPONIBLE" ); break;
                case DiagnosticCode::RequirementNotApplicable:
                    title = Localization::FromSpanish( "REQUISITO NO APLICABLE" ); break;
                case DiagnosticCode::RequirementMissing:
                    title = Localization::FromSpanish( "REQUISITO REQUERIDO FALTANTE" ); break;
                case DiagnosticCode::RequirementDisabled:
                    title = Localization::FromSpanish( "REQUISITO DESHABILITADO" ); break;
                case DiagnosticCode::RequirementUnusable:
                    title = Localization::FromSpanish( "REQUISITO NO UTILIZABLE" ); break;
                case DiagnosticCode::RequirementAmbiguous:
                    title = Localization::FromSpanish( "REQUISITO AMBIGUO" ); break;
                case DiagnosticCode::OptionalRequirementMissing:
                    title = Localization::FromSpanish( "REQUISITO OPCIONAL FALTANTE" ); break;
                case DiagnosticCode::DependencyCycle:
                    title = Localization::FromSpanish( "CICLO DE DEPENDENCIAS" ); break;
                case DiagnosticCode::ModConflict:
                    title = Localization::FromSpanish( "CONFLICTO ENTRE MODS" ); break;
                case DiagnosticCode::HackConflict:
                    title = Localization::FromSpanish( "CONFLICTO ENTRE HACKS" ); break;
                case DiagnosticCode::ConflictReferenceMissing:
                    title = Localization::FromSpanish( "REFERENCIA DE CONFLICTO FALTANTE" ); break;
                case DiagnosticCode::ConflictReferenceAmbiguous:
                    title = Localization::FromSpanish( "REFERENCIA DE CONFLICTO AMBIGUA" ); break;
                default:
                    break;
                }
                if( diagnostic.code ==
                        DiagnosticCode::OptionalRequirementMissing ||
                    diagnostic.optional )
                {
                    title += Localization::FromSpanish( " [OPCIONAL]" );
                }
                else if( diagnostic.code ==
                             DiagnosticCode::RequirementMissing ||
                         diagnostic.code ==
                             DiagnosticCode::RequirementDisabled ||
                         diagnostic.code ==
                             DiagnosticCode::RequirementUnusable ||
                         diagnostic.code ==
                             DiagnosticCode::RequirementAmbiguous ||
                         diagnostic.code ==
                             DiagnosticCode::DependencyCycle ||
                         diagnostic.code == DiagnosticCode::ModConflict ||
                         diagnostic.code == DiagnosticCode::HackConflict )
                {
                    title += Localization::FromSpanish( " [REQUERIDO]" );
                }
                return title;
            }

            const char* ContentFindingTitle( ContentFindingCode code )
            {
                switch( code )
                {
                case ContentFindingCode::UnknownRoot:
                    return Localization::FromSpanish( "RAIZ DESCONOCIDA" );
                case ContentFindingCode::MetadataOnly:
                    return Localization::FromSpanish( "SOLO METADATOS" );
                case ContentFindingCode::KnownIgnoredEntry:
                    return Localization::FromSpanish( "ENTRADA IGNORADA CONOCIDA" );
                case ContentFindingCode::LuaNamespaceOnly:
                    return Localization::FromSpanish( "ESPACIO LUA PRIVADO" );
                case ContentFindingCode::LuaInitFile:
                    return Localization::FromSpanish( "ARCHIVO DE INICIO LUA" );
                case ContentFindingCode::TextOverrideFile:
                    return Localization::FromSpanish( "ARCHIVO DE TEXTO" );
                case ContentFindingCode::HackConfigFile:
                    return Localization::FromSpanish( "CONFIGURACION DE HACK" );
                case ContentFindingCode::MountedGameFile:
                    return Localization::FromSpanish( "ARCHIVO MONTADO EN EL VFS" );
                case ContentFindingCode::ProtectedArchive:
                    return Localization::FromSpanish( "ARCHIVO PROTEGIDO" );
                case ContentFindingCode::UnsafeArchivePath:
                    return Localization::FromSpanish( "RUTA INSEGURA EN EL ARCHIVO" );
                case ContentFindingCode::UnsafeVirtualPath:
                    return Localization::FromSpanish( "RUTA VIRTUAL INSEGURA" );
                case ContentFindingCode::DuplicateModPath:
                    return Localization::FromSpanish( "RUTA DUPLICADA EN EL MOD" );
                case ContentFindingCode::CustomTextLimit:
                    return Localization::FromSpanish( "LIMITE DE TEXTOS PERSONALIZADOS" );
                case ContentFindingCode::CustomTextTooLarge:
                    return Localization::FromSpanish( "TEXTO PERSONALIZADO DEMASIADO GRANDE" );
                case ContentFindingCode::CustomTextUnreadable:
                    return Localization::FromSpanish( "TEXTO PERSONALIZADO ILEGIBLE" );
                case ContentFindingCode::HackFileLimit:
                    return Localization::FromSpanish( "LIMITE DE ARCHIVOS DE HACK" );
                case ContentFindingCode::HackFileTooLarge:
                    return Localization::FromSpanish( "ARCHIVO DE HACK DEMASIADO GRANDE" );
                case ContentFindingCode::HackFileUnreadable:
                    return Localization::FromSpanish( "ARCHIVO DE HACK ILEGIBLE" );
                case ContentFindingCode::RewardScriptTooLarge:
                    return Localization::FromSpanish( "SCRIPT DE RECOMPENSA DEMASIADO GRANDE" );
                case ContentFindingCode::RewardScriptUnreadable:
                    return Localization::FromSpanish( "SCRIPT DE RECOMPENSA ILEGIBLE" );
                case ContentFindingCode::BlockedContent:
                    return Localization::FromSpanish( "CONTENIDO BLOQUEADO" );
                case ContentFindingCode::CustomFilesIniUnreadable:
                    return Localization::FromSpanish( "CUSTOMFILES.INI ILEGIBLE" );
                case ContentFindingCode::UnsafeCustomFilesRedirect:
                    return Localization::FromSpanish( "REDIRECCION INSEGURA EN CUSTOMFILES" );
                case ContentFindingCode::UnsafeCustomFilesHandler:
                    return Localization::FromSpanish( "HANDLER INSEGURO EN CUSTOMFILES" );
                default:
                    return Localization::FromSpanish( "HALLAZGO DE CONTENIDO" );
                }
            }

            const char* ConsistencyTitle( JointConsistencyCode code )
            {
                switch( code )
                {
                case JointConsistencyCode::DuplicateInstalledIdentity:
                    return Localization::FromSpanish( "IDENTIDAD DUPLICADA EN EL INVENTARIO" );
                case JointConsistencyCode::DuplicateSnapshotIdentity:
                    return Localization::FromSpanish( "IDENTIDAD DUPLICADA EN EL SNAPSHOT" );
                case JointConsistencyCode::EnabledValidModMissingFromSnapshot:
                    return Localization::FromSpanish( "MOD HABILITADO AUSENTE DEL SNAPSHOT" );
                case JointConsistencyCode::SnapshotContentWithoutEnabledValidMod:
                    return Localization::FromSpanish( "CONTENIDO SIN MOD HABILITADO" );
                default:
                    return Localization::FromSpanish( "INCONSISTENCIA" );
                }
            }

            const char* SurfaceText( JointCollisionSurface surface )
            {
                switch( surface )
                {
                case JointCollisionSurface::VfsMountedPath:
                    return Localization::FromSpanish( "RUTA VFS MONTADA" );
                case JointCollisionSurface::RootHackConfig:
                    return Localization::FromSpanish( "CONFIGURACION DE HACK" );
                case JointCollisionSurface::CustomTextFile:
                    return Localization::FromSpanish( "ARCHIVO DE TEXTO PERSONALIZADO" );
                case JointCollisionSurface::PerModNamespace:
                    return Localization::FromSpanish( "ESPACIO PRIVADO DEL MOD" );
                default:
                    return Localization::FromSpanish( "COLISION" );
                }
            }

            const char* CollisionClassText( JointCollisionClass value )
            {
                switch( value )
                {
                case JointCollisionClass::Coexisting:              return Localization::FromSpanish( "COEXISTE" );
                case JointCollisionClass::Mergeable:               return Localization::FromSpanish( "FUSIONABLE" );
                case JointCollisionClass::PriorityReplacement:     return Localization::FromSpanish( "REEMPLAZO" );
                case JointCollisionClass::PotentialIncompatibility:
                    return Localization::FromSpanish( "POSIBLE INCOMPATIBILIDAD" );
                case JointCollisionClass::Undetermined:
                default:                                           return Localization::FromSpanish( "INDETERMINADO" );
                }
            }

            const char* ResolutionText( JointResolutionOutcome value )
            {
                switch( value )
                {
                case JointResolutionOutcome::PriorityWinner:
                    return Localization::FromSpanish( "GANADOR POR PRIORIDAD" );
                case JointResolutionOutcome::MergedByKey:
                    return Localization::FromSpanish( "FUSION POR CLAVE" );
                case JointResolutionOutcome::Composed:
                    return Localization::FromSpanish( "COMPUESTO" );
                case JointResolutionOutcome::Suppressed:
                    return Localization::FromSpanish( "SUPRIMIDO / NO PUBLICADO" );
                case JointResolutionOutcome::PerModNamespace:
                default:
                    return Localization::FromSpanish( "ESPACIO PRIVADO POR MOD" );
                }
            }

            void AppendDetail( std::string& detail, const std::string& value )
            {
                if( value.empty() )
                {
                    return;
                }
                if( !detail.empty() )
                {
                    detail += "  ";
                }
                detail += value;
            }

            std::string Numbered( const char* prefix, std::size_t value )
            {
                std::ostringstream out;
                out << prefix << value;
                return out.str();
            }
        }

        CompatibilityViewModel::CompatibilityViewModel()
            : m_Report( NULL )
        {
        }

        void CompatibilityViewModel::SetReport(
            const JointCompatibilityReport* report )
        {
            m_Report = report;
            Rebuild();
        }

        void CompatibilityViewModel::Clear()
        {
            SetReport( NULL );
        }

        bool CompatibilityViewModel::HasReport() const
        {
            return m_Report != NULL;
        }

        const JointCompatibilityReport* CompatibilityViewModel::GetReport() const
        {
            return m_Report;
        }

        const CompatibilitySummary& CompatibilityViewModel::GetSummary() const
        {
            return m_Summary;
        }

        CompatibilityModStatus CompatibilityViewModel::GetModStatus(
            const std::string& fileName ) const
        {
            std::map< std::string, CompatibilityModStatus >::const_iterator it =
                m_ModStatuses.find( Lower( fileName ) );
            return it != m_ModStatuses.end()
                ? it->second : CompatibilityModStatus();
        }

        const std::vector< CompatibilityRow >&
        CompatibilityViewModel::GetGlobalRows() const
        {
            return m_GlobalRows;
        }

        const std::vector< CompatibilityRow >&
        CompatibilityViewModel::GetModDetailRows() const
        {
            return m_ModDetailRows;
        }

        bool CompatibilityViewModel::IsHeader( const CompatibilityRow& row )
        {
            return row.kind == CompatibilityRowKind::Header;
        }

        const char* CompatibilityViewModel::ToneBadgeText( CompatibilityTone tone )
        {
            switch( tone )
            {
            case CompatibilityTone::Error:        return Localization::FromSpanish( "ERROR" );
            case CompatibilityTone::Warning:      return Localization::FromSpanish( "AVISO" );
            case CompatibilityTone::Info:         return Localization::FromSpanish( "INFO" );
            case CompatibilityTone::Undetermined: return Localization::FromSpanish( "INDETERMINADO" );
            case CompatibilityTone::Coexisting:   return Localization::FromSpanish( "COEXISTE" );
            case CompatibilityTone::Replacement:  return Localization::FromSpanish( "REEMPLAZO" );
            case CompatibilityTone::Mergeable:    return Localization::FromSpanish( "FUSIONABLE" );
            case CompatibilityTone::Neutral:
            default:                              return Localization::FromSpanish( "NEUTRO" );
            }
        }

        const char* CompatibilityViewModel::ToneSymbol( CompatibilityTone tone )
        {
            switch( tone )
            {
            case CompatibilityTone::Error:        return "!";
            case CompatibilityTone::Warning:      return "~";
            case CompatibilityTone::Info:         return "i";
            case CompatibilityTone::Undetermined: return "?";
            case CompatibilityTone::Coexisting:   return "=";
            case CompatibilityTone::Replacement:  return ">";
            case CompatibilityTone::Mergeable:    return "+";
            case CompatibilityTone::Neutral:
            default:                              return "-";
            }
        }

        const char* CompatibilityViewModel::SectionTitle(
            CompatibilitySection section )
        {
            switch( section )
            {
            case CompatibilitySection::Consistency:
                return Localization::FromSpanish( "PROBLEMAS DE CONSISTENCIA" );
            case CompatibilitySection::Diagnostics:
                return Localization::FromSpanish( "DEPENDENCIAS, HACKS Y CONFLICTOS" );
            case CompatibilitySection::Collisions:
                return Localization::FromSpanish( "COLISIONES Y PARTICIPANTES" );
            case CompatibilitySection::ContentFindings:
                return Localization::FromSpanish( "HALLAZGOS DE CONTENIDO" );
            default:
                return Localization::FromSpanish( "COMPATIBILIDAD" );
            }
        }

        const char* CompatibilityViewModel::RoleText( JointParticipantRole role )
        {
            switch( role )
            {
            case JointParticipantRole::Winner:
                return Localization::FromSpanish( "GANADOR" );
            case JointParticipantRole::CoexistingProvider:
                return Localization::FromSpanish( "PROVEEDOR COEXISTENTE" );
            case JointParticipantRole::Shadowed:
            default:
                return Localization::FromSpanish( "DESPLAZADO" );
            }
        }

        void CompatibilityViewModel::AddHeader(
            std::vector< CompatibilityRow >& rows,
            CompatibilitySection section ) const
        {
            CompatibilityRow row;
            row.kind = CompatibilityRowKind::Header;
            row.section = section;
            row.tone = CompatibilityTone::Info;
            rows.push_back( row );
        }

        void CompatibilityViewModel::AddNotice(
            std::vector< CompatibilityRow >& rows,
            CompatibilityNotice notice, CompatibilityTone tone ) const
        {
            CompatibilityRow row;
            row.kind = CompatibilityRowKind::Notice;
            row.notice = notice;
            row.tone = tone;
            rows.push_back( row );
        }

        void CompatibilityViewModel::AddDiagnostics(
            std::vector< CompatibilityRow >& rows,
            std::size_t compatibilityModIndex ) const
        {
            if( m_Report == NULL ||
                compatibilityModIndex >= m_Report->compatibility.mods.size() )
            {
                return;
            }
            const ModCompatibilityReport& mod =
                m_Report->compatibility.mods[ compatibilityModIndex ];
            for( std::size_t d = 0; d < mod.diagnostics.size(); ++d )
            {
                CompatibilityRow row;
                row.kind = CompatibilityRowKind::Diagnostic;
                row.tone = SeverityTone( mod.diagnostics[ d ].severity );
                row.compatibilityModIndex = compatibilityModIndex;
                row.diagnosticIndex = d;
                rows.push_back( row );
            }
        }

        void CompatibilityViewModel::AddCollision(
            std::vector< CompatibilityRow >& rows, std::size_t collisionIndex,
            bool includeParticipants ) const
        {
            if( m_Report == NULL ||
                collisionIndex >= m_Report->collisions.size() )
            {
                return;
            }
            const JointCollision& collision =
                m_Report->collisions[ collisionIndex ];
            CompatibilityRow row;
            row.kind = CompatibilityRowKind::Collision;
            row.tone = CollisionTone( collision );
            row.collisionIndex = collisionIndex;
            rows.push_back( row );

            if( !includeParticipants )
            {
                return;
            }
            for( std::size_t p = 0; p < collision.participants.size(); ++p )
            {
                CompatibilityRow participantRow;
                participantRow.kind = CompatibilityRowKind::Participant;
                participantRow.tone =
                    ParticipantTone( collision.participants[ p ].role );
                participantRow.collisionIndex = collisionIndex;
                participantRow.participantIndex = p;
                participantRow.modAssessmentIndex =
                    collision.participants[ p ].modIndex;
                participantRow.contentIndex =
                    collision.participants[ p ].contentIndex;
                rows.push_back( participantRow );
            }
        }

        void CompatibilityViewModel::AddContentFindings(
            std::vector< CompatibilityRow >& rows,
            std::size_t contentIndex ) const
        {
            if( m_Report == NULL || !m_Report->snapshot ||
                contentIndex >= m_Report->snapshot->GetContents().size() )
            {
                return;
            }
            const ModContent& content =
                m_Report->snapshot->GetContents()[ contentIndex ];
            for( std::size_t f = 0; f < content.findings.size(); ++f )
            {
                CompatibilityRow row;
                row.kind = CompatibilityRowKind::ContentFinding;
                row.tone = ContentSeverityTone( content.findings[ f ].severity );
                row.contentIndex = contentIndex;
                row.findingIndex = f;
                rows.push_back( row );
            }
        }

        void CompatibilityViewModel::AddConsistency(
            std::vector< CompatibilityRow >& rows ) const
        {
            if( m_Report == NULL )
            {
                return;
            }
            for( std::size_t i = 0; i < m_Report->consistency.size(); ++i )
            {
                CompatibilityRow row;
                row.kind = CompatibilityRowKind::Consistency;
                row.tone = SeverityTone( m_Report->consistency[ i ].severity );
                row.consistencyIndex = i;
                rows.push_back( row );
            }
        }

        void CompatibilityViewModel::BuildSummaryAndStatuses()
        {
            m_Summary = CompatibilitySummary();
            m_ModsByLower.clear();
            m_ModStatuses.clear();
            if( m_Report == NULL )
            {
                return;
            }

            for( std::size_t i = 0; i < m_Report->mods.size(); ++i )
            {
                m_ModsByLower[ Lower( m_Report->mods[ i ].fileName ) ]
                    .push_back( i );
            }

            for( std::size_t m = 0;
                 m < m_Report->compatibility.mods.size(); ++m )
            {
                const std::vector< CompatibilityDiagnostic >& diagnostics =
                    m_Report->compatibility.mods[ m ].diagnostics;
                m_Summary.diagnostics +=
                    static_cast< unsigned int >( diagnostics.size() );
                for( std::size_t d = 0; d < diagnostics.size(); ++d )
                {
                    const DiagnosticSeverity severity = diagnostics[ d ].severity;
                    if( severity == DiagnosticSeverity::Error )
                    {
                        ++m_Summary.errors;
                    }
                    else if( severity == DiagnosticSeverity::Warning )
                    {
                        ++m_Summary.warnings;
                    }
                    else
                    {
                        ++m_Summary.infos;
                    }
                }
            }

            if( m_Report->snapshot )
            {
                const std::vector< ModContent >& contents =
                    m_Report->snapshot->GetContents();
                for( std::size_t c = 0; c < contents.size(); ++c )
                {
                    m_Summary.contentFindings += static_cast< unsigned int >(
                        contents[ c ].findings.size() );
                    for( std::size_t f = 0;
                         f < contents[ c ].findings.size(); ++f )
                    {
                        const ContentFindingSeverity severity =
                            contents[ c ].findings[ f ].severity;
                        if( severity == ContentFindingSeverity::Error )
                        {
                            ++m_Summary.errors;
                        }
                        else if( severity == ContentFindingSeverity::Warning )
                        {
                            ++m_Summary.warnings;
                        }
                        else
                        {
                            ++m_Summary.infos;
                        }
                    }
                }
            }

            m_Summary.collisions = static_cast< unsigned int >(
                m_Report->collisions.size() );
            for( std::size_t i = 0; i < m_Report->collisions.size(); ++i )
            {
                const JointCollision& collision = m_Report->collisions[ i ];
                switch( collision.classification )
                {
                case JointCollisionClass::Coexisting:
                    ++m_Summary.coexisting;
                    break;
                case JointCollisionClass::Mergeable:
                    ++m_Summary.mergeable;
                    break;
                case JointCollisionClass::PriorityReplacement:
                    ++m_Summary.replacements;
                    break;
                case JointCollisionClass::Undetermined:
                    ++m_Summary.undetermined;
                    break;
                case JointCollisionClass::PotentialIncompatibility:
                    if( collision.severity == DiagnosticSeverity::Error )
                    {
                        ++m_Summary.errors;
                    }
                    else
                    {
                        ++m_Summary.warnings;
                    }
                    break;
                default:
                    break;
                }
            }

            m_Summary.consistency = static_cast< unsigned int >(
                m_Report->consistency.size() );
            for( std::size_t i = 0; i < m_Report->consistency.size(); ++i )
            {
                if( m_Report->consistency[ i ].severity ==
                    DiagnosticSeverity::Error )
                {
                    ++m_Summary.errors;
                }
                else if( m_Report->consistency[ i ].severity ==
                         DiagnosticSeverity::Warning )
                {
                    ++m_Summary.warnings;
                }
                else
                {
                    ++m_Summary.infos;
                }
            }

            for( std::map< std::string,
                           std::vector< std::size_t > >::const_iterator it =
                     m_ModsByLower.begin();
                 it != m_ModsByLower.end(); ++it )
            {
                CompatibilityModStatus status;
                status.known = true;
                if( it->second.size() > 1 )
                {
                    // Never choose one of several duplicate identities.
                    status.ambiguousIdentity = true;
                    status.tone = CompatibilityTone::Warning;
                    status.badge = "DUP";
                    status.issueCount = static_cast< unsigned int >(
                        it->second.size() );
                    m_ModStatuses[ it->first ] = status;
                    continue;
                }

                const std::size_t assessmentIndex = it->second[ 0 ];
                const JointModAssessment& assessment =
                    m_Report->mods[ assessmentIndex ];
                unsigned int errors = 0;
                unsigned int warnings = 0;
                unsigned int undetermined = 0;

                if( assessment.compatibilityModIndex <
                    m_Report->compatibility.mods.size() )
                {
                    const std::vector< CompatibilityDiagnostic >& diagnostics =
                        m_Report->compatibility.mods[
                            assessment.compatibilityModIndex ].diagnostics;
                    for( std::size_t d = 0; d < diagnostics.size(); ++d )
                    {
                        if( diagnostics[ d ].severity ==
                            DiagnosticSeverity::Error )
                        {
                            ++errors;
                        }
                        else if( diagnostics[ d ].severity ==
                                 DiagnosticSeverity::Warning )
                        {
                            ++warnings;
                        }
                    }
                }

                if( m_Report->snapshot &&
                    assessment.contentIndex <
                        m_Report->snapshot->GetContents().size() )
                {
                    const std::vector< ContentFinding >& findings =
                        m_Report->snapshot->GetContents()[
                            assessment.contentIndex ].findings;
                    for( std::size_t f = 0; f < findings.size(); ++f )
                    {
                        if( findings[ f ].severity ==
                            ContentFindingSeverity::Error )
                        {
                            ++errors;
                        }
                        else if( findings[ f ].severity ==
                                 ContentFindingSeverity::Warning )
                        {
                            ++warnings;
                        }
                    }
                }

                for( std::size_t c = 0;
                     c < m_Report->collisions.size(); ++c )
                {
                    const JointCollision& collision =
                        m_Report->collisions[ c ];
                    bool participates = false;
                    for( std::size_t p = 0;
                         p < collision.participants.size(); ++p )
                    {
                        if( collision.participants[ p ].modIndex ==
                            assessmentIndex )
                        {
                            participates = true;
                            break;
                        }
                    }
                    if( !participates )
                    {
                        continue;
                    }
                    if( collision.classification ==
                        JointCollisionClass::Undetermined )
                    {
                        ++undetermined;
                    }
                    else if( collision.classification ==
                             JointCollisionClass::PotentialIncompatibility )
                    {
                        if( collision.severity == DiagnosticSeverity::Error )
                        {
                            ++errors;
                        }
                        else
                        {
                            ++warnings;
                        }
                    }
                }

                for( std::size_t i = 0;
                     i < m_Report->consistency.size(); ++i )
                {
                    const JointConsistencyFinding& finding =
                        m_Report->consistency[ i ];
                    if( !SameName( finding.fileName, assessment.fileName ) ||
                        finding.code ==
                            JointConsistencyCode::DuplicateInstalledIdentity ||
                        finding.code ==
                            JointConsistencyCode::DuplicateSnapshotIdentity )
                    {
                        continue;
                    }
                    if( finding.severity == DiagnosticSeverity::Error )
                    {
                        ++errors;
                    }
                    else if( finding.severity == DiagnosticSeverity::Warning )
                    {
                        ++warnings;
                    }
                }

                status.issueCount = errors + warnings + undetermined;
                if( assessment.state == JointModState::Invalid )
                {
                    if( status.issueCount == 0 )
                    {
                        status.issueCount = 1;
                    }
                    status.tone = CompatibilityTone::Error;
                    status.badge = "INV";
                }
                else if( errors > 0 )
                {
                    status.tone = CompatibilityTone::Error;
                    status.badge = std::string( Localization::Pick(
                        "E:", "E:", "E:", "E:", "F:" ) ) +
                        std::to_string( errors );
                }
                else if( warnings > 0 )
                {
                    status.tone = CompatibilityTone::Warning;
                    status.badge = std::string( Localization::Pick(
                        "A:", "W:", "A:", "A:", "W:" ) ) +
                        std::to_string( warnings );
                }
                else if( undetermined > 0 )
                {
                    status.tone = CompatibilityTone::Undetermined;
                    status.badge = "?:" + std::to_string( undetermined );
                }
                else if( assessment.state == JointModState::ValidDisabled )
                {
                    status.tone = CompatibilityTone::Neutral;
                    status.badge = "OFF";
                }
                else
                {
                    status.tone = CompatibilityTone::Coexisting;
                    status.badge = "OK";
                }
                m_ModStatuses[ it->first ] = status;
            }
        }

        void CompatibilityViewModel::BuildGlobalRows()
        {
            m_GlobalRows.clear();
            if( m_Report == NULL )
            {
                return;
            }

            if( !m_Report->consistency.empty() )
            {
                AddHeader( m_GlobalRows, CompatibilitySection::Consistency );
                AddConsistency( m_GlobalRows );
                AddNotice( m_GlobalRows,
                           CompatibilityNotice::ConsistencySuppressesCollisions,
                           CompatibilityTone::Warning );
            }

            bool hasDiagnostics = false;
            for( std::size_t m = 0;
                 m < m_Report->compatibility.mods.size(); ++m )
            {
                if( !m_Report->compatibility.mods[ m ].diagnostics.empty() )
                {
                    hasDiagnostics = true;
                    break;
                }
            }
            if( hasDiagnostics )
            {
                AddHeader( m_GlobalRows, CompatibilitySection::Diagnostics );
                for( std::size_t m = 0;
                     m < m_Report->compatibility.mods.size(); ++m )
                {
                    AddDiagnostics( m_GlobalRows, m );
                }
            }

            if( !m_Report->collisions.empty() )
            {
                AddHeader( m_GlobalRows, CompatibilitySection::Collisions );
                for( std::size_t c = 0;
                     c < m_Report->collisions.size(); ++c )
                {
                    AddCollision( m_GlobalRows, c, true );
                }
            }

            bool hasFindings = false;
            if( m_Report->snapshot )
            {
                const std::vector< ModContent >& contents =
                    m_Report->snapshot->GetContents();
                for( std::size_t c = 0; c < contents.size(); ++c )
                {
                    if( !contents[ c ].findings.empty() )
                    {
                        hasFindings = true;
                        break;
                    }
                }
            }
            if( hasFindings )
            {
                AddHeader( m_GlobalRows, CompatibilitySection::ContentFindings );
                const std::vector< ModContent >& contents =
                    m_Report->snapshot->GetContents();
                for( std::size_t c = 0; c < contents.size(); ++c )
                {
                    AddContentFindings( m_GlobalRows, c );
                }
            }

            if( m_GlobalRows.empty() )
            {
                AddNotice( m_GlobalRows, CompatibilityNotice::NoIssues,
                           CompatibilityTone::Coexisting );
            }
        }

        void CompatibilityViewModel::Rebuild()
        {
            m_ModDetailRows.clear();
            BuildSummaryAndStatuses();
            BuildGlobalRows();
        }

        bool CompatibilityViewModel::BuildModDetail(
            const std::string& fileName )
        {
            m_ModDetailRows.clear();
            if( m_Report == NULL )
            {
                return false;
            }
            const std::map< std::string, std::vector< std::size_t > >::
                const_iterator found = m_ModsByLower.find( Lower( fileName ) );
            if( found == m_ModsByLower.end() || found->second.size() != 1 )
            {
                return false;
            }

            const std::size_t assessmentIndex = found->second[ 0 ];
            const JointModAssessment& assessment =
                m_Report->mods[ assessmentIndex ];
            std::vector< CompatibilityRow > rows;

            if( assessment.compatibilityModIndex <
                    m_Report->compatibility.mods.size() &&
                !m_Report->compatibility.mods[
                    assessment.compatibilityModIndex ].diagnostics.empty() )
            {
                AddHeader( rows, CompatibilitySection::Diagnostics );
                AddDiagnostics( rows, assessment.compatibilityModIndex );
            }

            std::vector< std::size_t > involvedCollisions;
            for( std::size_t c = 0; c < m_Report->collisions.size(); ++c )
            {
                const JointCollision& collision = m_Report->collisions[ c ];
                for( std::size_t p = 0;
                     p < collision.participants.size(); ++p )
                {
                    if( collision.participants[ p ].modIndex ==
                        assessmentIndex )
                    {
                        involvedCollisions.push_back( c );
                        break;
                    }
                }
            }
            if( !involvedCollisions.empty() )
            {
                AddHeader( rows, CompatibilitySection::Collisions );
                for( std::size_t i = 0;
                     i < involvedCollisions.size(); ++i )
                {
                    AddCollision( rows, involvedCollisions[ i ], true );
                }
            }

            if( m_Report->snapshot &&
                assessment.contentIndex <
                    m_Report->snapshot->GetContents().size() &&
                !m_Report->snapshot->GetContents()[
                    assessment.contentIndex ].findings.empty() )
            {
                AddHeader( rows, CompatibilitySection::ContentFindings );
                AddContentFindings( rows, assessment.contentIndex );
            }

            bool hasConsistency = false;
            for( std::size_t i = 0;
                 i < m_Report->consistency.size(); ++i )
            {
                if( SameName( m_Report->consistency[ i ].fileName,
                              assessment.fileName ) )
                {
                    hasConsistency = true;
                    break;
                }
            }
            if( hasConsistency )
            {
                AddHeader( rows, CompatibilitySection::Consistency );
                for( std::size_t i = 0;
                     i < m_Report->consistency.size(); ++i )
                {
                    if( !SameName( m_Report->consistency[ i ].fileName,
                                   assessment.fileName ) )
                    {
                        continue;
                    }
                    CompatibilityRow row;
                    row.kind = CompatibilityRowKind::Consistency;
                    row.tone = SeverityTone(
                        m_Report->consistency[ i ].severity );
                    row.consistencyIndex = i;
                    rows.push_back( row );
                }
            }

            if( rows.empty() )
            {
                if( assessment.state == JointModState::Invalid )
                {
                    AddNotice( rows, CompatibilityNotice::InvalidMod,
                               CompatibilityTone::Error );
                }
                else if( assessment.state == JointModState::ValidDisabled )
                {
                    AddNotice( rows, CompatibilityNotice::DisabledMod,
                               CompatibilityTone::Neutral );
                }
                else
                {
                    AddNotice( rows, CompatibilityNotice::NoIssues,
                               CompatibilityTone::Coexisting );
                }
            }
            m_ModDetailRows.swap( rows );
            return true;
        }

        std::string CompatibilityViewModel::GetRowBadge(
            const CompatibilityRow& row ) const
        {
            switch( row.kind )
            {
            case CompatibilityRowKind::Header:
                return std::string();
            case CompatibilityRowKind::Diagnostic:
                return std::string( ToneSymbol( row.tone ) ) + " " +
                       ToneBadgeText( row.tone );
            case CompatibilityRowKind::Collision:
                if( m_Report != NULL &&
                    row.collisionIndex < m_Report->collisions.size() )
                {
                    const char* text = CollisionClassText(
                        m_Report->collisions[ row.collisionIndex ].classification );
                    return std::string( ToneSymbol( row.tone ) ) + " " + text;
                }
                return ToneBadgeText( row.tone );
            case CompatibilityRowKind::Participant:
                if( m_Report != NULL &&
                    row.collisionIndex < m_Report->collisions.size() &&
                    row.participantIndex <
                        m_Report->collisions[ row.collisionIndex ]
                            .participants.size() )
                {
                    return RoleText(
                        m_Report->collisions[ row.collisionIndex ]
                            .participants[ row.participantIndex ].role );
                }
                return Localization::FromSpanish( "PARTICIPANTE" );
            case CompatibilityRowKind::ContentFinding:
            case CompatibilityRowKind::Notice:
            default:
                return std::string( ToneSymbol( row.tone ) ) + " " +
                       ToneBadgeText( row.tone );
            case CompatibilityRowKind::Consistency:
                return std::string( ToneSymbol( row.tone ) ) +
                       Localization::FromSpanish( " CONSISTENCIA" );
            }
        }

        std::string CompatibilityViewModel::GetRowTitle(
            const CompatibilityRow& row ) const
        {
            if( row.kind == CompatibilityRowKind::Header )
            {
                return SectionTitle( row.section );
            }
            if( row.kind == CompatibilityRowKind::Notice )
            {
                switch( row.notice )
                {
                case CompatibilityNotice::ConsistencySuppressesCollisions:
                    return Localization::FromSpanish( "COLISIONES VFS NO CALCULADAS" );
                case CompatibilityNotice::NoIssues:
                    return Localization::FromSpanish( "SIN INCIDENCIAS" );
                case CompatibilityNotice::InvalidMod:
                    return Localization::FromSpanish( "MOD INVALIDO" );
                case CompatibilityNotice::DisabledMod:
                    return Localization::FromSpanish( "MOD DESHABILITADO" );
                default:
                    return Localization::FromSpanish( "AVISO" );
                }
            }
            if( m_Report == NULL )
            {
                return std::string();
            }

            switch( row.kind )
            {
            case CompatibilityRowKind::Diagnostic:
                if( row.compatibilityModIndex <
                        m_Report->compatibility.mods.size() &&
                    row.diagnosticIndex <
                        m_Report->compatibility.mods[
                            row.compatibilityModIndex ].diagnostics.size() )
                {
                    const CompatibilityDiagnostic& diagnostic =
                        m_Report->compatibility.mods[
                            row.compatibilityModIndex ].diagnostics[
                                row.diagnosticIndex ];
                    return DiagnosticTitle( diagnostic );
                }
                break;
            case CompatibilityRowKind::Collision:
                if( row.collisionIndex < m_Report->collisions.size() )
                {
                    const JointCollision& collision =
                        m_Report->collisions[ row.collisionIndex ];
                    return std::string( SurfaceText( collision.surface ) ) +
                           ": " + collision.path;
                }
                break;
            case CompatibilityRowKind::Participant:
                if( row.collisionIndex < m_Report->collisions.size() &&
                    row.participantIndex <
                        m_Report->collisions[ row.collisionIndex ]
                            .participants.size() )
                {
                    const JointParticipant& participant =
                        m_Report->collisions[ row.collisionIndex ]
                            .participants[ row.participantIndex ];
                    std::string title = participant.modFileName;
                    if( !participant.archiveEntryPath.empty() )
                    {
                        title += "  ·  " + participant.archiveEntryPath;
                    }
                    return title;
                }
                break;
            case CompatibilityRowKind::ContentFinding:
                if( m_Report->snapshot &&
                    row.contentIndex <
                        m_Report->snapshot->GetContents().size() &&
                    row.findingIndex <
                        m_Report->snapshot->GetContents()[
                            row.contentIndex ].findings.size() )
                {
                    const ContentFinding& finding =
                        m_Report->snapshot->GetContents()[
                            row.contentIndex ].findings[ row.findingIndex ];
                    std::string title =
                        ContentFindingTitle( finding.code );
                    if( !finding.path.empty() )
                    {
                        title += "  ·  " + finding.path;
                    }
                    return title;
                }
                break;
            case CompatibilityRowKind::Consistency:
                if( row.consistencyIndex < m_Report->consistency.size() )
                {
                    const JointConsistencyFinding& finding =
                        m_Report->consistency[ row.consistencyIndex ];
                    return std::string( ConsistencyTitle( finding.code ) ) +
                           "  ·  " + finding.fileName;
                }
                break;
            default:
                break;
            }
            return std::string();
        }

        std::string CompatibilityViewModel::GetRowDetail(
            const CompatibilityRow& row ) const
        {
            if( row.kind == CompatibilityRowKind::Header ||
                m_Report == NULL )
            {
                return std::string();
            }
            if( row.kind == CompatibilityRowKind::Notice )
            {
                switch( row.notice )
                {
                case CompatibilityNotice::ConsistencySuppressesCollisions:
                    return Localization::FromSpanish(
                        "El inventario y el snapshot publicado no coinciden; "
                        "no se interpreta la ausencia de colisiones como "
                        "compatibilidad." );
                case CompatibilityNotice::NoIssues:
                    return Localization::FromSpanish(
                        "No se encontraron dependencias, conflictos, "
                        "colisiones ni hallazgos que reportar." );
                case CompatibilityNotice::InvalidMod:
                    return Localization::FromSpanish(
                        "El escaner rechazo este archivo; no se monta en el "
                        "snapshot VFS." );
                case CompatibilityNotice::DisabledMod:
                    return Localization::FromSpanish(
                        "El mod esta deshabilitado y no se monta en el "
                        "snapshot VFS." );
                default:
                    return std::string();
                }
            }

            switch( row.kind )
            {
            case CompatibilityRowKind::Diagnostic:
                if( row.compatibilityModIndex <
                        m_Report->compatibility.mods.size() &&
                    row.diagnosticIndex <
                        m_Report->compatibility.mods[
                            row.compatibilityModIndex ].diagnostics.size() )
                {
                    const CompatibilityDiagnostic& diagnostic =
                        m_Report->compatibility.mods[
                            row.compatibilityModIndex ].diagnostics[
                                row.diagnosticIndex ];
                    std::string detail = diagnostic.message;
                    if( !diagnostic.path.empty() )
                    {
                        AppendDetail( detail,
                                      Localization::FromSpanish( "Ruta: " ) + diagnostic.path );
                    }
                    if( !diagnostic.relatedMod.empty() )
                    {
                        AppendDetail( detail,
                                      Localization::FromSpanish( "Mod relacionado: " ) +
                                          diagnostic.relatedMod );
                    }
                    if( !diagnostic.relatedHack.empty() )
                    {
                        AppendDetail( detail,
                                      Localization::FromSpanish( "Hack relacionado: " ) +
                                          diagnostic.relatedHack );
                    }
                    if( !diagnostic.relatedMods.empty() )
                    {
                        std::string joined;
                        for( std::size_t i = 0;
                             i < diagnostic.relatedMods.size(); ++i )
                        {
                            if( i > 0 )
                            {
                                joined += ", ";
                            }
                            joined += diagnostic.relatedMods[ i ];
                        }
                        AppendDetail( detail, Localization::FromSpanish( "Candidatos: " ) + joined );
                    }
                    return detail;
                }
                break;
            case CompatibilityRowKind::Collision:
                if( row.collisionIndex < m_Report->collisions.size() )
                {
                    const JointCollision& collision =
                        m_Report->collisions[ row.collisionIndex ];
                    std::string detail = collision.rationale;
                    AppendDetail( detail, std::string( Localization::FromSpanish( "Clase: " ) ) +
                                          CollisionClassText(
                                              collision.classification ) );
                    AppendDetail( detail, std::string( Localization::FromSpanish( "Resolucion: " ) ) +
                                          ResolutionText(
                                              collision.resolution ) );
                    if( collision.hasVfsConflict )
                    {
                        AppendDetail( detail,
                                      Numbered( Localization::FromSpanish( "Conflicto VFS #" ),
                                                collision.vfsConflictIndex ) );
                    }
                    return detail;
                }
                break;
            case CompatibilityRowKind::Participant:
                if( row.collisionIndex < m_Report->collisions.size() &&
                    row.participantIndex <
                        m_Report->collisions[ row.collisionIndex ]
                            .participants.size() )
                {
                    const JointParticipant& participant =
                        m_Report->collisions[ row.collisionIndex ]
                            .participants[ row.participantIndex ];
                    std::string detail = std::string( Localization::FromSpanish( "Rol: " ) ) +
                        RoleText( participant.role );
                    if( participant.modIndex != kJointNoIndex )
                    {
                        AppendDetail( detail,
                                      Numbered( Localization::FromSpanish( "Mod #" ), participant.modIndex ) );
                    }
                    if( participant.contentIndex != kJointNoIndex )
                    {
                        AppendDetail( detail, Numbered(
                            Localization::FromSpanish( "Contenido #" ), participant.contentIndex ) );
                    }
                    AppendDetail( detail,
                                  Localization::FromSpanish( "Entrada: " ) + participant.archiveEntryPath );
                    return detail;
                }
                break;
            case CompatibilityRowKind::ContentFinding:
                if( m_Report->snapshot &&
                    row.contentIndex <
                        m_Report->snapshot->GetContents().size() &&
                    row.findingIndex <
                        m_Report->snapshot->GetContents()[
                            row.contentIndex ].findings.size() )
                {
                    const ContentFinding& finding =
                        m_Report->snapshot->GetContents()[
                            row.contentIndex ].findings[ row.findingIndex ];
                    std::string detail = finding.message;
                    if( !finding.path.empty() )
                    {
                        AppendDetail( detail, Localization::FromSpanish( "Ruta: " ) + finding.path );
                    }
                    return detail;
                }
                break;
            case CompatibilityRowKind::Consistency:
                if( row.consistencyIndex < m_Report->consistency.size() )
                {
                    return m_Report->consistency[ row.consistencyIndex ].message;
                }
                break;
            default:
                break;
            }
            return std::string();
        }
    }
}
