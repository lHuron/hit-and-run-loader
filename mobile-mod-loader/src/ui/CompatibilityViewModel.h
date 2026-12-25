#ifndef MOBILE_MOD_LOADER_COMPATIBILITY_VIEW_MODEL_H
#define MOBILE_MOD_LOADER_COMPATIBILITY_VIEW_MODEL_H

//=============================================================================
// CompatibilityViewModel (stage 6)
//
// Headless presentation model for JointCompatibilityReport. Rows keep only
// indices into the live report/snapshot; titles and details are resolved on
// demand so diagnostics, findings, collision rationales and messages are
// never copied into parallel lists. No SDL dependency.
//=============================================================================

#include "../compat/JointCompatibility.h"

#include <cstddef>
#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        enum class CompatibilityTone
        {
            Neutral,
            Info,
            Error,
            Warning,
            Undetermined,
            Coexisting,
            Replacement,
            Mergeable
        };

        enum class CompatibilitySection
        {
            Consistency,
            Diagnostics,
            Collisions,
            ContentFindings
        };

        enum class CompatibilityNotice
        {
            None,
            ConsistencySuppressesCollisions,
            NoIssues,
            InvalidMod,
            DisabledMod
        };

        enum class CompatibilityRowKind
        {
            Header,
            Notice,
            Diagnostic,
            Collision,
            Participant,
            ContentFinding,
            Consistency
        };

        struct CompatibilityRow
        {
            CompatibilityRow()
                : kind( CompatibilityRowKind::Notice ),
                  tone( CompatibilityTone::Neutral ),
                  section( CompatibilitySection::Diagnostics ),
                  notice( CompatibilityNotice::None ),
                  modAssessmentIndex( kJointNoIndex ),
                  compatibilityModIndex( kJointNoIndex ),
                  diagnosticIndex( kJointNoIndex ),
                  collisionIndex( kJointNoIndex ),
                  participantIndex( kJointNoIndex ),
                  contentIndex( kJointNoIndex ),
                  findingIndex( kJointNoIndex ),
                  consistencyIndex( kJointNoIndex )
            {
            }

            CompatibilityRowKind kind;
            CompatibilityTone tone;
            CompatibilitySection section;
            CompatibilityNotice notice;

            // Exact references into JointCompatibilityReport / snapshot.
            std::size_t modAssessmentIndex;
            std::size_t compatibilityModIndex;
            std::size_t diagnosticIndex;
            std::size_t collisionIndex;
            std::size_t participantIndex;
            std::size_t contentIndex;
            std::size_t findingIndex;
            std::size_t consistencyIndex;
        };

        struct CompatibilitySummary
        {
            CompatibilitySummary()
                : errors( 0 ), warnings( 0 ), infos( 0 ),
                  undetermined( 0 ), coexisting( 0 ), replacements( 0 ),
                  mergeable( 0 ), consistency( 0 ), collisions( 0 ),
                  diagnostics( 0 ), contentFindings( 0 )
            {
            }

            unsigned int errors;
            unsigned int warnings;
            unsigned int infos;
            unsigned int undetermined;
            unsigned int coexisting;
            unsigned int replacements;
            unsigned int mergeable;
            unsigned int consistency;
            unsigned int collisions;
            unsigned int diagnostics;
            unsigned int contentFindings;
        };

        struct CompatibilityModStatus
        {
            CompatibilityModStatus()
                : known( false ), ambiguousIdentity( false ),
                  tone( CompatibilityTone::Neutral ), issueCount( 0 )
            {
            }

            bool known;
            bool ambiguousIdentity;
            CompatibilityTone tone;
            unsigned int issueCount;
            std::string badge; // short card label derived from the report
        };

        class CompatibilityViewModel
        {
        public:
            CompatibilityViewModel();

            // Always rebuilds. The report must outlive the view model.
            void SetReport( const JointCompatibilityReport* report );
            void Clear();
            bool HasReport() const;
            const JointCompatibilityReport* GetReport() const;

            const CompatibilitySummary& GetSummary() const;
            CompatibilityModStatus GetModStatus(
                const std::string& fileName ) const;

            const std::vector< CompatibilityRow >& GetGlobalRows() const;

            // Builds the rows for one mod. Returns false without guessing when
            // the identity is absent or duplicated.
            bool BuildModDetail( const std::string& fileName );
            const std::vector< CompatibilityRow >& GetModDetailRows() const;

            // Resolved presentation text. Original messages stay in the
            // report/snapshot and are returned by reference-equivalent lookup.
            std::string GetRowTitle( const CompatibilityRow& row ) const;
            std::string GetRowDetail( const CompatibilityRow& row ) const;
            std::string GetRowBadge( const CompatibilityRow& row ) const;

            static bool IsHeader( const CompatibilityRow& row );
            static const char* ToneBadgeText( CompatibilityTone tone );
            static const char* ToneSymbol( CompatibilityTone tone );
            static const char* SectionTitle( CompatibilitySection section );
            static const char* RoleText( JointParticipantRole role );

        private:
            void Rebuild();
            void BuildSummaryAndStatuses();
            void BuildGlobalRows();
            void AddHeader( std::vector< CompatibilityRow >& rows,
                            CompatibilitySection section ) const;
            void AddNotice( std::vector< CompatibilityRow >& rows,
                            CompatibilityNotice notice,
                            CompatibilityTone tone ) const;
            void AddDiagnostics( std::vector< CompatibilityRow >& rows,
                                 std::size_t compatibilityModIndex ) const;
            void AddCollision( std::vector< CompatibilityRow >& rows,
                               std::size_t collisionIndex,
                               bool includeParticipants ) const;
            void AddContentFindings( std::vector< CompatibilityRow >& rows,
                                     std::size_t contentIndex ) const;
            void AddConsistency( std::vector< CompatibilityRow >& rows ) const;

            const JointCompatibilityReport* m_Report;
            CompatibilitySummary m_Summary;
            std::vector< CompatibilityRow > m_GlobalRows;
            std::vector< CompatibilityRow > m_ModDetailRows;
            std::map< std::string, std::vector< std::size_t > > m_ModsByLower;
            std::map< std::string, CompatibilityModStatus > m_ModStatuses;
        };
    }
}

#endif // MOBILE_MOD_LOADER_COMPATIBILITY_VIEW_MODEL_H
