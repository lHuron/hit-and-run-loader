#include "JointCompatibility.h"

#include "../Localization.h"
#include "../util/PathUtils.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace MobileModLoader
{
    namespace
    {
        bool SameName( const std::string& a, const std::string& b )
        {
            return PathUtils::ToLowerAscii( a ) == PathUtils::ToLowerAscii( b );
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
            if( a.metadata.internalName != b.metadata.internalName )
            {
                return a.metadata.internalName < b.metadata.internalName;
            }
            if( a.metadata.name != b.metadata.name )
            {
                return a.metadata.name < b.metadata.name;
            }
            if( a.metadata.author != b.metadata.author )
            {
                return a.metadata.author < b.metadata.author;
            }
            if( a.metadata.version != b.metadata.version )
            {
                return a.metadata.version < b.metadata.version;
            }
            if( a.metadata.description != b.metadata.description )
            {
                return a.metadata.description < b.metadata.description;
            }
            if( a.metadata.commandLine != b.metadata.commandLine )
            {
                return a.metadata.commandLine < b.metadata.commandLine;
            }
            const std::vector< ModDeclaration >& da = a.metadata.declarations;
            const std::vector< ModDeclaration >& db = b.metadata.declarations;
            if( da.size() != db.size() )
            {
                return da.size() < db.size();
            }
            for( std::size_t i = 0; i < da.size(); ++i )
            {
                if( da[ i ].kind != db[ i ].kind )
                {
                    return static_cast< int >( da[ i ].kind ) <
                           static_cast< int >( db[ i ].kind );
                }
                if( da[ i ].value != db[ i ].value )
                {
                    return da[ i ].value < db[ i ].value;
                }
                if( da[ i ].section != db[ i ].section )
                {
                    return da[ i ].section < db[ i ].section;
                }
                if( da[ i ].sectionIndex != db[ i ].sectionIndex )
                {
                    return da[ i ].sectionIndex < db[ i ].sectionIndex;
                }
            }
            return false;
        }

        bool ConsistencyLess( const JointConsistencyFinding& a,
                              const JointConsistencyFinding& b )
        {
            if( a.code != b.code )
            {
                return static_cast< int >( a.code ) <
                       static_cast< int >( b.code );
            }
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
            if( a.severity != b.severity )
            {
                return static_cast< int >( a.severity ) <
                       static_cast< int >( b.severity );
            }
            return a.message < b.message;
        }

        bool SameConsistency( const JointConsistencyFinding& a,
                              const JointConsistencyFinding& b )
        {
            return a.code == b.code && a.severity == b.severity &&
                   a.fileName == b.fileName && a.message == b.message;
        }

        int RoleRank( JointParticipantRole role )
        {
            switch( role )
            {
            case JointParticipantRole::Winner:            return 0;
            case JointParticipantRole::CoexistingProvider: return 1;
            case JointParticipantRole::Shadowed:          return 2;
            }
            return 3;
        }

        bool ParticipantLess( const JointParticipant& a,
                              const JointParticipant& b )
        {
            const int rankA = RoleRank( a.role );
            const int rankB = RoleRank( b.role );
            if( rankA != rankB )
            {
                return rankA < rankB;
            }
            const std::string lowerA = PathUtils::ToLowerAscii( a.modFileName );
            const std::string lowerB = PathUtils::ToLowerAscii( b.modFileName );
            if( lowerA != lowerB )
            {
                return lowerA < lowerB;
            }
            if( a.modFileName != b.modFileName )
            {
                return a.modFileName < b.modFileName;
            }
            if( a.archiveEntryPath != b.archiveEntryPath )
            {
                return a.archiveEntryPath < b.archiveEntryPath;
            }
            if( a.contentIndex != b.contentIndex )
            {
                return a.contentIndex < b.contentIndex;
            }
            return a.modIndex < b.modIndex;
        }

        bool CollisionLess( const JointCollision& a, const JointCollision& b )
        {
            if( a.surface != b.surface )
            {
                return static_cast< int >( a.surface ) <
                       static_cast< int >( b.surface );
            }
            const std::string lowerA = PathUtils::ToLowerAscii( a.path );
            const std::string lowerB = PathUtils::ToLowerAscii( b.path );
            if( lowerA != lowerB )
            {
                return lowerA < lowerB;
            }
            if( a.path != b.path )
            {
                return a.path < b.path;
            }
            if( a.classification != b.classification )
            {
                return static_cast< int >( a.classification ) <
                       static_cast< int >( b.classification );
            }
            if( a.reason != b.reason )
            {
                return static_cast< int >( a.reason ) <
                       static_cast< int >( b.reason );
            }
            if( a.resolution != b.resolution )
            {
                return static_cast< int >( a.resolution ) <
                       static_cast< int >( b.resolution );
            }
            if( a.severity != b.severity )
            {
                return static_cast< int >( a.severity ) <
                       static_cast< int >( b.severity );
            }
            if( a.hasVfsConflict != b.hasVfsConflict )
            {
                return a.hasVfsConflict < b.hasVfsConflict;
            }
            if( a.vfsConflictIndex != b.vfsConflictIndex )
            {
                return a.vfsConflictIndex < b.vfsConflictIndex;
            }
            return a.rationale < b.rationale;
        }

        struct ModLookup
        {
            std::map< std::string, std::size_t > first;
            std::map< std::string, std::size_t > enabled;

            void Add( const std::string& fileName, std::size_t modIndex,
                      bool validEnabled )
            {
                const std::string lower =
                    PathUtils::ToLowerAscii( fileName );
                if( first.find( lower ) == first.end() )
                {
                    first[ lower ] = modIndex;
                }
                if( validEnabled && enabled.find( lower ) == enabled.end() )
                {
                    enabled[ lower ] = modIndex;
                }
            }

            std::size_t Find( const std::string& fileName ) const
            {
                const std::string lower =
                    PathUtils::ToLowerAscii( fileName );
                std::map< std::string, std::size_t >::const_iterator it =
                    enabled.find( lower );
                if( it != enabled.end() )
                {
                    return it->second;
                }
                it = first.find( lower );
                if( it != first.end() )
                {
                    return it->second;
                }
                return kJointNoIndex;
            }
        };

        struct ContentLookup
        {
            std::map< std::string, std::vector< std::size_t > > byLower;

            std::size_t Find( const std::string& fileName ) const
            {
                const std::string lower =
                    PathUtils::ToLowerAscii( fileName );
                std::map< std::string,
                          std::vector< std::size_t > >::const_iterator it =
                    byLower.find( lower );
                if( it == byLower.end() || it->second.empty() )
                {
                    return kJointNoIndex;
                }
                return it->second.front();
            }
        };

        struct FileProvider
        {
            std::size_t contentIndex;
            std::string modFileName;
            std::string path;
        };

        bool FileProviderLess( const FileProvider& a, const FileProvider& b )
        {
            // Highest snapshot priority first: contents are stored in
            // ascending priority order.
            if( a.contentIndex != b.contentIndex )
            {
                return a.contentIndex > b.contentIndex;
            }
            const std::string lowerA = PathUtils::ToLowerAscii( a.modFileName );
            const std::string lowerB = PathUtils::ToLowerAscii( b.modFileName );
            if( lowerA != lowerB )
            {
                return lowerA < lowerB;
            }
            if( a.modFileName != b.modFileName )
            {
                return a.modFileName < b.modFileName;
            }
            return a.path < b.path;
        }

        std::size_t DistinctModCount( const std::vector< FileProvider >& providers )
        {
            std::set< std::string > names;
            for( std::size_t i = 0; i < providers.size(); ++i )
            {
                names.insert( PathUtils::ToLowerAscii(
                    providers[ i ].modFileName ) );
            }
            return names.size();
        }

        JointParticipant MakeParticipant( const ModLookup& mods,
                                          const ContentLookup& contents,
                                          const std::string& modFileName,
                                          std::size_t contentIndex,
                                          const std::string& archiveEntryPath,
                                          JointParticipantRole role )
        {
            JointParticipant participant;
            participant.modFileName = modFileName;
            participant.modIndex = mods.Find( modFileName );
            participant.contentIndex = contentIndex == kJointNoIndex
                ? contents.Find( modFileName ) : contentIndex;
            participant.archiveEntryPath = archiveEntryPath;
            participant.role = role;
            return participant;
        }

        void SortParticipants( JointCollision& collision )
        {
            std::sort( collision.participants.begin(),
                       collision.participants.end(), ParticipantLess );
        }

        bool IsRewardScriptKey( const std::string& normalizedKey )
        {
            // Same two reward scripts handled by ModContentRegistry's
            // composer/suppressor. No other mounted path has a verified
            // merge contract.
            return normalizedKey == "scripts/missions/rewards.mfk" ||
                   normalizedKey == "scripts/missions/e3rwrds.mfk";
        }

        bool IsAdditiveHackConfig( const std::string& normalizedKey )
        {
            // Only CustomDialogueCharacterCodes.ini has a verified additive
            // contract: CustomDialogueCharacterCodesHack calls
            // GetMergedHackEntries(), which merges by (section, key) and lets
            // higher-priority mods override duplicate values. Other root
            // INI/XML files are consumed as a whole file or by setting, so
            // they stay Undetermined.
            return normalizedKey == "customdialoguecharactercodes.ini";
        }

        void CollectResourcesRecursive(
            const VfsSnapshot& snapshot,
            const std::string& modFileName,
            const std::string& directory,
            int depth,
            std::map< std::string, std::string >& out )
        {
            if( depth > 64 )
            {
                return;
            }
            std::vector< std::pair< std::string, bool > > entries;
            if( !snapshot.GetModDirectoryEntries( modFileName, directory,
                                                  entries ) )
            {
                return;
            }
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                std::string child = directory.empty()
                    ? entries[ i ].first
                    : directory + "/" + entries[ i ].first;
                std::string normalized;
                if( !PathUtils::NormalizeVirtualPath( child, normalized ) )
                {
                    continue;
                }
                const std::string lower =
                    PathUtils::ToLowerAscii( normalized );
                if( entries[ i ].second )
                {
                    CollectResourcesRecursive( snapshot, modFileName,
                                               normalized, depth + 1, out );
                }
                else if( lower.compare( 0, 10, "resources/" ) == 0 )
                {
                    if( out.find( lower ) == out.end() )
                    {
                        out[ lower ] = normalized;
                    }
                }
            }
        }

        // Per-mod namespace files never enter the merged VFS. They coexist
        // because each mod's archive is addressed separately (/Mods/<mod>/...).
        void CollectNamespacePaths(
            const VfsSnapshot& snapshot,
            const ModContent& content,
            std::map< std::string, std::string >& out )
        {
            out.clear();
            if( content.protectedMod )
            {
                return;
            }
            std::vector< std::pair< std::string, bool > > entries;
            if( !snapshot.GetModDirectoryEntries( content.modFileName, "",
                                                  entries ) )
            {
                return;
            }
            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                std::string normalized;
                if( !PathUtils::NormalizeVirtualPath( entries[ i ].first,
                                                      normalized ) )
                {
                    continue;
                }
                const std::string lower =
                    PathUtils::ToLowerAscii( normalized );
                if( entries[ i ].second )
                {
                    if( lower == "resources" )
                    {
                        CollectResourcesRecursive( snapshot,
                                                   content.modFileName,
                                                   normalized, 0, out );
                    }
                    continue;
                }
                if( lower == "meta.ini" || lower == "customfiles.ini" ||
                    lower == "customfiles.lua" )
                {
                    if( out.find( lower ) == out.end() )
                    {
                        out[ lower ] = normalized;
                    }
                }
            }
        }
    }

    JointCompatibilityEvaluator::JointCompatibilityEvaluator(
        const HackRegistry& catalog )
        : m_Catalog( catalog )
    {
    }

    JointCompatibilityReport JointCompatibilityEvaluator::Evaluate(
        const JointCompatibilityInput& input ) const
    {
        JointCompatibilityReport report;
        report.snapshot = input.snapshot;

        // Canonical order makes the whole report independent of the input
        // vector order, including duplicate identities.
        std::vector< CompatibilityInputMod > installed = input.installedMods;
        std::sort( installed.begin(), installed.end(), InputLess );

        // Duplicate identities are reported even without a snapshot.
        for( std::size_t i = 0; i < installed.size(); )
        {
            std::size_t j = i + 1;
            while( j < installed.size() &&
                   SameName( installed[ i ].fileName, installed[ j ].fileName ) )
            {
                ++j;
            }
            if( j - i > 1 )
            {
                JointConsistencyFinding finding;
                finding.code = JointConsistencyCode::DuplicateInstalledIdentity;
                finding.severity = DiagnosticSeverity::Warning;
                finding.fileName = installed[ i ].fileName;
                finding.message = std::string( Localization::Pick(
                    "Identidad de mod duplicada en el inventario: ",
                    "Duplicate mod identity in inventory: ",
                    "Identité de mod en double dans l'inventaire : ",
                    "Identidade de mod duplicada no inventário: ",
                    "Doppelte Mod-Identität im Inventar: " ) ) +
                    PathUtils::ToLowerAscii( installed[ i ].fileName ) +
                    " (" + std::to_string(
                        static_cast< unsigned long long >( j - i ) ) +
                    Localization::Pick( " entradas).", " entries).",
                                        " entrées).", " entradas).",
                                        " Einträge)." );
                report.consistency.push_back( finding );
            }
            i = j;
        }

        // The compatibility engine runs exactly once per joint evaluation.
        CompatibilityEngine engine( m_Catalog );
        report.compatibility = engine.Evaluate( installed );

        std::map< std::string, std::vector< std::size_t > > compatByLower;
        for( std::size_t i = 0; i < report.compatibility.mods.size(); ++i )
        {
            compatByLower[ PathUtils::ToLowerAscii(
                report.compatibility.mods[ i ].fileName ) ].push_back( i );
        }
        std::map< std::string, std::size_t > compatCursor;

        ContentLookup contentLookup;
        if( report.snapshot )
        {
            const std::vector< ModContent >& contents =
                report.snapshot->GetContents();
            for( std::size_t i = 0; i < contents.size(); ++i )
            {
                contentLookup.byLower[ PathUtils::ToLowerAscii(
                    contents[ i ].modFileName ) ].push_back( i );
            }
        }

        ModLookup modLookup;
        std::map< std::string, bool > hasEnabledValidByLower;
        for( std::size_t i = 0; i < installed.size(); ++i )
        {
            const CompatibilityInputMod& mod = installed[ i ];
            JointModAssessment assessment;
            assessment.fileName = mod.fileName;
            if( !mod.valid )
            {
                assessment.state = JointModState::Invalid;
            }
            else if( mod.enabled )
            {
                assessment.state = JointModState::ValidEnabled;
            }
            else
            {
                assessment.state = JointModState::ValidDisabled;
            }

            const std::string lower =
                PathUtils::ToLowerAscii( mod.fileName );
            std::map< std::string,
                      std::vector< std::size_t > >::const_iterator cit =
                compatByLower.find( lower );
            if( cit != compatByLower.end() )
            {
                const std::size_t cursor = compatCursor[ lower ]++;
                if( cursor < cit->second.size() )
                {
                    assessment.compatibilityModIndex = cit->second[ cursor ];
                }
            }

            if( report.snapshot )
            {
                const std::size_t contentIndex = contentLookup.Find(
                    mod.fileName );
                if( contentIndex != kJointNoIndex )
                {
                    assessment.inSnapshot = true;
                    assessment.contentIndex = contentIndex;
                }
            }

            report.mods.push_back( assessment );
            const std::size_t assessmentIndex = report.mods.size() - 1;
            modLookup.Add( mod.fileName, assessmentIndex,
                           assessment.state == JointModState::ValidEnabled );
            if( assessment.state == JointModState::ValidEnabled )
            {
                hasEnabledValidByLower[ lower ] = true;
            }
        }

        if( report.snapshot )
        {
            const std::vector< ModContent >& contents =
                report.snapshot->GetContents();

            // Duplicate identities inside the snapshot, deterministic by
            // lowercase identity.
            for( std::map< std::string,
                           std::vector< std::size_t > >::const_iterator it =
                     contentLookup.byLower.begin();
                 it != contentLookup.byLower.end(); ++it )
            {
                if( it->second.size() <= 1 )
                {
                    continue;
                }
                JointConsistencyFinding finding;
                finding.code = JointConsistencyCode::DuplicateSnapshotIdentity;
                finding.severity = DiagnosticSeverity::Warning;
                finding.fileName = contents[ it->second.front() ].modFileName;
                finding.message = std::string( Localization::Pick(
                    "Identidad de mod duplicada en el snapshot: ",
                    "Duplicate mod identity in snapshot: ",
                    "Identité de mod en double dans l'instantané : ",
                    "Identidade de mod duplicada no snapshot: ",
                    "Doppelte Mod-Identität im Snapshot: " ) ) +
                    it->first + " (" + std::to_string(
                        static_cast< unsigned long long >( it->second.size() ) ) +
                    Localization::Pick( " entradas).", " entries).",
                                        " entrées).", " entradas).",
                                        " Einträge)." );
                report.consistency.push_back( finding );
            }

            // Enabled valid mods absent from the snapshot.
            std::set< std::string > missingSeen;
            for( std::size_t i = 0; i < report.mods.size(); ++i )
            {
                const JointModAssessment& assessment = report.mods[ i ];
                if( assessment.state != JointModState::ValidEnabled ||
                    assessment.inSnapshot )
                {
                    continue;
                }
                const std::string lower =
                    PathUtils::ToLowerAscii( assessment.fileName );
                if( !missingSeen.insert( lower ).second )
                {
                    continue;
                }
                JointConsistencyFinding finding;
                finding.code =
                    JointConsistencyCode::EnabledValidModMissingFromSnapshot;
                finding.severity = DiagnosticSeverity::Warning;
                finding.fileName = assessment.fileName;
                finding.message = std::string( Localization::Pick(
                    "Mod valido habilitado ausente del snapshot: ",
                    "Enabled valid mod missing from snapshot: ",
                    "Mod valide activé absent de l'instantané : ",
                    "Mod válido ativado ausente do snapshot: ",
                    "Aktivierter gültiger Mod fehlt im Snapshot: " ) ) +
                    assessment.fileName + ".";
                report.consistency.push_back( finding );
            }

            // Snapshot content not backed by an enabled valid installed mod.
            for( std::map< std::string,
                           std::vector< std::size_t > >::const_iterator it =
                     contentLookup.byLower.begin();
                 it != contentLookup.byLower.end(); ++it )
            {
                if( hasEnabledValidByLower.find( it->first ) !=
                    hasEnabledValidByLower.end() )
                {
                    continue;
                }
                JointConsistencyFinding finding;
                finding.code =
                    JointConsistencyCode::SnapshotContentWithoutEnabledValidMod;
                finding.severity = DiagnosticSeverity::Warning;
                finding.fileName = contents[ it->second.front() ].modFileName;
                finding.message = std::string( Localization::Pick(
                    "Contenido del snapshot sin mod valido habilitado en el inventario: ",
                    "Snapshot content without a valid enabled mod in the inventory: ",
                    "Contenu de l'instantané sans mod valide activé dans l'inventaire : ",
                    "Conteúdo do snapshot sem mod válido ativado no inventário: ",
                    "Snapshot-Inhalt ohne gültigen aktivierten Mod im Inventar: " ) ) +
                    contents[ it->second.front() ].modFileName + ".";
                report.consistency.push_back( finding );
            }
        }

        std::sort( report.consistency.begin(), report.consistency.end(),
                   ConsistencyLess );
        report.consistency.erase(
            std::unique( report.consistency.begin(), report.consistency.end(),
                         SameConsistency ),
            report.consistency.end() );

        // A snapshot that does not match the installed inventory is stale or
        // ambiguous. Do not derive joint collisions from it; report the
        // inconsistency instead.
        if( report.snapshot && report.consistency.empty() )
        {
            const VfsSnapshot& snapshot = *report.snapshot;
            const std::vector< VfsConflict >& conflicts =
                snapshot.GetConflicts();

            for( std::size_t conflictIndex = 0;
                 conflictIndex < conflicts.size(); ++conflictIndex )
            {
                const VfsConflict& conflict = conflicts[ conflictIndex ];
                if( conflict.candidates.size() < 2 )
                {
                    continue;
                }

                std::string key = VirtualFileSystem::MakeKey( conflict.path );
                if( key.empty() )
                {
                    key = PathUtils::ToLowerAscii( conflict.path );
                }

                std::set< std::string > distinctMods;
                for( std::size_t c = 0;
                     c < conflict.candidates.size(); ++c )
                {
                    distinctMods.insert( PathUtils::ToLowerAscii(
                        conflict.candidates[ c ].modFileName ) );
                }

                JointCollision collision;
                collision.surface = JointCollisionSurface::VfsMountedPath;
                collision.path = conflict.path;
                collision.hasVfsConflict = true;
                collision.vfsConflictIndex = conflictIndex;

                std::vector< JointParticipantRole > roles(
                    conflict.candidates.size(),
                    JointParticipantRole::Shadowed );

                if( distinctMods.size() <= 1 )
                {
                    // Same mod, same virtual path from multiple roots. This is
                    // source precedence inside one mod, not a mod-to-mod
                    // conflict.
                    collision.classification =
                        JointCollisionClass::PriorityReplacement;
                    collision.reason =
                        JointCollisionReason::SameModSourcePrecedence;
                    collision.resolution =
                        JointResolutionOutcome::PriorityWinner;
                    collision.severity = DiagnosticSeverity::Info;
                    collision.rationale = Localization::Pick(
                        "El mismo mod aporta la misma ruta desde varias raices; gana el candidato con menor sourceRank.",
                        "The same mod provides the same path from multiple roots; the candidate with the lowest sourceRank wins.",
                        "Le même mod fournit le même chemin depuis plusieurs racines ; le candidat avec le sourceRank le plus bas gagne.",
                        "O mesmo mod fornece o mesmo caminho a partir de várias raízes; vence o candidato com menor sourceRank.",
                        "Derselbe Mod liefert denselben Pfad aus mehreren Wurzeln; der Kandidat mit dem niedrigsten sourceRank gewinnt." );
                    roles[ 0 ] = JointParticipantRole::Winner;
                }
                else if( IsRewardScriptKey( key ) )
                {
                    // Reward scripts are special: ask the snapshot for the
                    // effective result before classifying the raw conflict.
                    VfsFile resolved;
                    const bool resolves = snapshot.Resolve( conflict.path,
                                                            resolved );
                    if( resolves && resolved.generated )
                    {
                        collision.classification =
                            JointCollisionClass::Mergeable;
                        collision.reason =
                            JointCollisionReason::ComposedRewardScript;
                        collision.resolution =
                            JointResolutionOutcome::Composed;
                        collision.severity = DiagnosticSeverity::Info;
                        collision.rationale = Localization::Pick(
                            "El compositor de recompensas fusiona los scripts de los mods en un archivo generado (Resolve devuelve generated=true).",
                            "The reward composer merges the mod scripts into a generated file (Resolve returns generated=true).",
                            "Le composeur de récompenses fusionne les scripts des mods dans un fichier généré (Resolve renvoie generated=true).",
                            "O compositor de recompensas funde os scripts dos mods em um arquivo gerado (Resolve retorna generated=true).",
                            "Der Belohnungs-Composer führt die Mod-Skripte in einer generierten Datei zusammen (Resolve liefert generated=true)." );
                        std::fill( roles.begin(), roles.end(),
                                   JointParticipantRole::CoexistingProvider );
                    }
                    else if( !resolves )
                    {
                        collision.classification =
                            JointCollisionClass::PotentialIncompatibility;
                        collision.reason =
                            JointCollisionReason::RewardCompositionNotPublished;
                        collision.resolution =
                            JointResolutionOutcome::Suppressed;
                        collision.severity = DiagnosticSeverity::Warning;
                        collision.rationale = Localization::Pick(
                            "La ruta de recompensa fue suprimida (Resolve no devuelve archivo); la composicion no se publico.",
                            "The reward path was suppressed (Resolve does not return a file); the composition was not published.",
                            "Le chemin de récompense a été supprimé (Resolve ne renvoie pas de fichier) ; la composition n'a pas été publiée.",
                            "O caminho de recompensa foi suprimido (Resolve não retorna arquivo); a composição não foi publicada.",
                            "Der Belohnungspfad wurde unterdrückt (Resolve liefert keine Datei); die Zusammenstellung wurde nicht veröffentlicht." );
                        std::fill( roles.begin(), roles.end(),
                                   JointParticipantRole::CoexistingProvider );
                    }
                    else
                    {
                        collision.classification =
                            JointCollisionClass::PotentialIncompatibility;
                        collision.reason =
                            JointCollisionReason::RewardCompositionNotPublished;
                        collision.resolution =
                            JointResolutionOutcome::PriorityWinner;
                        collision.severity = DiagnosticSeverity::Warning;
                        collision.rationale = Localization::Pick(
                            "La ruta de recompensa conserva un ganador directo (Resolve no devuelve un archivo generado); la composicion no se publico.",
                            "The reward path keeps a direct winner (Resolve does not return a generated file); the composition was not published.",
                            "Le chemin de récompense conserve un gagnant direct (Resolve ne renvoie pas de fichier généré) ; la composition n'a pas été publiée.",
                            "O caminho de recompensa mantém um vencedor direto (Resolve não retorna um arquivo gerado); a composição não foi publicada.",
                            "Der Belohnungspfad behält einen direkten Gewinner (Resolve liefert keine generierte Datei); die Zusammenstellung wurde nicht veröffentlicht." );
                        roles[ 0 ] = JointParticipantRole::Winner;
                    }
                }
                else
                {
                    // No verified merge or replacement contract exists for
                    // generic mounted paths. Stay conservative.
                    collision.classification =
                        JointCollisionClass::Undetermined;
                    collision.reason =
                        JointCollisionReason::UnclassifiedVfsPath;
                    collision.resolution =
                        JointResolutionOutcome::PriorityWinner;
                    collision.severity = DiagnosticSeverity::Warning;
                    collision.rationale = Localization::Pick(
                        "Varios mods comparten una ruta montada; el VFS elige un ganador por prioridad, pero no existe un contrato de fusion o reemplazo verificado.",
                        "Several mods share a mounted path; the VFS picks a winner by priority, but there is no verified merge or replacement contract.",
                        "Plusieurs mods partagent un chemin monté ; le VFS choisit un gagnant par priorité, mais il n'existe aucun contrat de fusion ou de remplacement vérifié.",
                        "Vários mods compartilham um caminho montado; o VFS escolhe um vencedor por prioridade, mas não existe um contrato de fusão ou substituição verificado.",
                        "Mehrere Mods teilen sich einen eingehängten Pfad; das VFS wählt einen Gewinner nach Priorität, aber es gibt keinen verifizierten Zusammenführungs- oder Ersetzungsvertrag." );
                    roles[ 0 ] = JointParticipantRole::Winner;
                }

                for( std::size_t c = 0;
                     c < conflict.candidates.size(); ++c )
                {
                    const VfsFile& candidate = conflict.candidates[ c ];
                    collision.participants.push_back(
                        MakeParticipant( modLookup, contentLookup,
                                         candidate.modFileName,
                                         kJointNoIndex,
                                         candidate.archiveEntryPath,
                                         roles[ c ] ) );
                }
                SortParticipants( collision );
                report.collisions.push_back( collision );
            }

            const std::vector< ModContent >& contents =
                snapshot.GetContents();

            // Shared root hack files. They are not in the VFS, but APIs that
            // read them choose either a winner or a (section,key) merge.
            std::map< std::string, std::vector< FileProvider > > hackGroups;
            for( std::size_t c = 0; c < contents.size(); ++c )
            {
                const ModContent& content = contents[ c ];
                for( std::size_t h = 0;
                     h < content.hackFiles.size(); ++h )
                {
                    FileProvider provider;
                    provider.contentIndex = c;
                    provider.modFileName = content.modFileName;
                    provider.path = content.hackFiles[ h ].name;
                    hackGroups[ PathUtils::ToLowerAscii(
                        provider.path ) ].push_back( provider );
                }
            }
            for( std::map< std::string,
                           std::vector< FileProvider > >::iterator it =
                     hackGroups.begin();
                 it != hackGroups.end(); ++it )
            {
                if( DistinctModCount( it->second ) <= 1 )
                {
                    continue;
                }
                std::sort( it->second.begin(), it->second.end(),
                           FileProviderLess );
                JointCollision collision;
                collision.surface = JointCollisionSurface::RootHackConfig;
                collision.path = it->second.front().path;

                std::vector< JointParticipantRole > roles(
                    it->second.size(),
                    JointParticipantRole::CoexistingProvider );
                if( IsAdditiveHackConfig( it->first ) )
                {
                    collision.classification = JointCollisionClass::Mergeable;
                    collision.reason =
                        JointCollisionReason::AdditiveHackConfiguration;
                    collision.resolution =
                        JointResolutionOutcome::MergedByKey;
                    collision.severity = DiagnosticSeverity::Info;
                    collision.rationale = Localization::Pick(
                        "GetMergedHackEntries fusiona las entradas por (seccion, clave) y la mayor prioridad sobrescribe solo las claves duplicadas.",
                        "GetMergedHackEntries merges entries by (section, key), and the highest priority only overrides duplicate keys.",
                        "GetMergedHackEntries fusionne les entrées par (section, clé) et la priorité la plus élevée ne remplace que les clés en double.",
                        "GetMergedHackEntries funde as entradas por (seção, chave) e a maior prioridade substitui apenas as chaves duplicadas.",
                        "GetMergedHackEntries führt Einträge nach (Abschnitt, Schlüssel) zusammen, und die höchste Priorität überschreibt nur doppelte Schlüssel." );
                }
                else
                {
                    collision.classification =
                        JointCollisionClass::Undetermined;
                    collision.reason =
                        JointCollisionReason::SharedRootHackWithoutMergeContract;
                    collision.resolution =
                        JointResolutionOutcome::PriorityWinner;
                    collision.severity = DiagnosticSeverity::Warning;
                    collision.rationale = Localization::Pick(
                        "Varios mods aportan el mismo archivo de configuracion raiz; no hay un contrato de fusion declarado para el consumidor y la prioridad decide el texto base.",
                        "Several mods provide the same root configuration file; no merge contract is declared for the consumer, and priority decides the base text.",
                        "Plusieurs mods fournissent le même fichier de configuration racine ; aucun contrat de fusion n'est déclaré pour le consommateur et la priorité décide du texte de base.",
                        "Vários mods fornecem o mesmo arquivo de configuração raiz; não há um contrato de fusão declarado para o consumidor e a prioridade decide o texto base.",
                        "Mehrere Mods liefern dieselbe Konfigurationsdatei im Stammverzeichnis; für den Verbraucher ist kein Zusammenführungsvertrag deklariert und die Priorität entscheidet über den Basistext." );
                    std::fill( roles.begin(), roles.end(),
                               JointParticipantRole::Shadowed );
                    roles[ 0 ] = JointParticipantRole::Winner;
                }

                for( std::size_t p = 0; p < it->second.size(); ++p )
                {
                    const FileProvider& provider = it->second[ p ];
                    collision.participants.push_back(
                        MakeParticipant( modLookup, contentLookup,
                                         provider.modFileName,
                                         provider.contentIndex,
                                         provider.path, roles[ p ] ) );
                }
                SortParticipants( collision );
                report.collisions.push_back( collision );
            }

            // Shared CustomText files: GetCustomTextOverride combines keys
            // from every mod and prefers the highest priority on collisions.
            std::map< std::string, std::vector< FileProvider > > textGroups;
            for( std::size_t c = 0; c < contents.size(); ++c )
            {
                const ModContent& content = contents[ c ];
                for( std::size_t t = 0;
                     t < content.customTextFiles.size(); ++t )
                {
                    FileProvider provider;
                    provider.contentIndex = c;
                    provider.modFileName = content.modFileName;
                    provider.path = content.customTextFiles[ t ].name;
                    textGroups[ PathUtils::ToLowerAscii(
                        provider.path ) ].push_back( provider );
                }
            }
            for( std::map< std::string,
                           std::vector< FileProvider > >::iterator it =
                     textGroups.begin();
                 it != textGroups.end(); ++it )
            {
                if( DistinctModCount( it->second ) <= 1 )
                {
                    continue;
                }
                std::sort( it->second.begin(), it->second.end(),
                           FileProviderLess );
                JointCollision collision;
                collision.surface = JointCollisionSurface::CustomTextFile;
                collision.path = it->second.front().path;
                collision.classification = JointCollisionClass::Mergeable;
                collision.reason = JointCollisionReason::CustomTextKeyOverride;
                collision.resolution = JointResolutionOutcome::MergedByKey;
                collision.severity = DiagnosticSeverity::Info;
                collision.rationale = Localization::Pick(
                    "GetCustomTextOverride combina claves de todos los mods y la mayor prioridad sobrescribe las claves duplicadas.",
                    "GetCustomTextOverride combines keys from all mods, and the highest priority overrides duplicate keys.",
                    "GetCustomTextOverride combine les clés de tous les mods et la priorité la plus élevée remplace les clés en double.",
                    "GetCustomTextOverride combina chaves de todos os mods e a maior prioridade substitui as chaves duplicadas.",
                    "GetCustomTextOverride kombiniert Schlüssel aus allen Mods, und die höchste Priorität überschreibt doppelte Schlüssel." );
                for( std::size_t p = 0; p < it->second.size(); ++p )
                {
                    const FileProvider& provider = it->second[ p ];
                    collision.participants.push_back(
                        MakeParticipant( modLookup, contentLookup,
                                         provider.modFileName,
                                         provider.contentIndex,
                                         provider.path,
                                         JointParticipantRole::CoexistingProvider ) );
                }
                SortParticipants( collision );
                report.collisions.push_back( collision );
            }

            // Per-mod namespace: Meta.ini, CustomFiles.ini/CustomFiles.lua
            // and Resources/ are addressed inside each mod archive, never
            // mounted into the shared VFS.
            std::map< std::string, std::vector< FileProvider > > namespaceGroups;
            for( std::size_t c = 0; c < contents.size(); ++c )
            {
                std::map< std::string, std::string > paths;
                CollectNamespacePaths( snapshot, contents[ c ], paths );
                for( std::map< std::string, std::string >::const_iterator it =
                         paths.begin(); it != paths.end(); ++it )
                {
                    FileProvider provider;
                    provider.contentIndex = c;
                    provider.modFileName = contents[ c ].modFileName;
                    provider.path = it->second;
                    namespaceGroups[ it->first ].push_back( provider );
                }
            }
            for( std::map< std::string,
                           std::vector< FileProvider > >::iterator it =
                     namespaceGroups.begin();
                 it != namespaceGroups.end(); ++it )
            {
                if( DistinctModCount( it->second ) <= 1 )
                {
                    continue;
                }
                std::sort( it->second.begin(), it->second.end(),
                           FileProviderLess );
                JointCollision collision;
                collision.surface = JointCollisionSurface::PerModNamespace;
                collision.path = it->second.front().path;
                collision.classification = JointCollisionClass::Coexisting;
                collision.reason = JointCollisionReason::PerModNamespace;
                collision.resolution = JointResolutionOutcome::PerModNamespace;
                collision.severity = DiagnosticSeverity::Info;
                collision.rationale = Localization::Pick(
                    "Archivo del espacio privado de cada mod (Meta.ini, CustomFiles.* o Resources/); coexiste por namespace y no compite en el VFS ni se fusiona entre mods.",
                    "File in each mod's private namespace (Meta.ini, CustomFiles.* or Resources/); it coexists by namespace and neither competes in the VFS nor merges between mods.",
                    "Fichier de l'espace privé de chaque mod (Meta.ini, CustomFiles.* ou Resources/) ; il coexiste par espace de noms, ne participe pas au VFS et n'est pas fusionné entre mods.",
                    "Arquivo do espaço privado de cada mod (Meta.ini, CustomFiles.* ou Resources/); coexiste por namespace, não compete no VFS e não é fundido entre mods.",
                    "Datei im privaten Namensraum des jeweiligen Mods (Meta.ini, CustomFiles.* oder Resources/); sie koexistiert pro Namensraum, konkurriert nicht im VFS und wird nicht zwischen Mods zusammengeführt." );
                for( std::size_t p = 0; p < it->second.size(); ++p )
                {
                    const FileProvider& provider = it->second[ p ];
                    collision.participants.push_back(
                        MakeParticipant( modLookup, contentLookup,
                                         provider.modFileName,
                                         provider.contentIndex,
                                         provider.path,
                                         JointParticipantRole::CoexistingProvider ) );
                }
                SortParticipants( collision );
                report.collisions.push_back( collision );
            }

            std::sort( report.collisions.begin(), report.collisions.end(),
                       CollisionLess );
        }

        return report;
    }
}
