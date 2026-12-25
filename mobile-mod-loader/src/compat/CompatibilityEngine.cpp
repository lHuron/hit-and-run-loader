#include "CompatibilityEngine.h"

#include "../Localization.h"
#include "util/PathUtils.h"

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

        bool FileNameLess( const std::string& a, const std::string& b )
        {
            const std::string lowerA = PathUtils::ToLowerAscii( a );
            const std::string lowerB = PathUtils::ToLowerAscii( b );
            if( lowerA != lowerB )
            {
                return lowerA < lowerB;
            }
            return a < b;
        }

        std::string Stem( const std::string& fileName )
        {
            const std::string lower = PathUtils::ToLowerAscii( fileName );
            const std::string suffix( ".lmlm" );
            if( lower.size() > suffix.size() &&
                lower.compare( lower.size() - suffix.size(), suffix.size(),
                               suffix ) == 0 )
            {
                return lower.substr( 0, lower.size() - suffix.size() );
            }
            return lower;
        }

        bool MatchesModToken( const std::string& token,
                              const CompatibilityInputMod& mod )
        {
            return SameName( token, mod.fileName ) ||
                   SameName( token, Stem( mod.fileName ) ) ||
                   ( !mod.metadata.internalName.empty() &&
                     SameName( token, mod.metadata.internalName ) );
        }

        std::string JoinNames( const std::vector< std::string >& names,
                               const std::string& separator )
        {
            std::string out;
            for( std::size_t i = 0; i < names.size(); ++i )
            {
                if( i > 0 )
                {
                    out += separator;
                }
                out += names[ i ];
            }
            return out;
        }

        std::string RequirementMessage( DiagnosticCode code, bool optional,
                                        const std::string& token,
                                        const std::string& target )
        {
            const std::string label =
                optional ? Localization::Pick(
                    "Requisito opcional", "Optional requirement",
                    "Exigence optionnelle", "Requisito opcional",
                    "Optionale Anforderung" )
                : Localization::Pick(
                    "Requisito", "Requirement", "Exigence", "Requisito",
                    "Anforderung" );
            const std::string suffix =
                target.empty() ? std::string() : ( " -> " + target );
            std::string phrase;
            switch( code )
            {
            case DiagnosticCode::RequirementSatisfied:
                phrase = Localization::Pick(
                    " satisfecho: ", " met: ", " satisfaite : ",
                    " atendido: ", " erfüllt: " );
                break;
            case DiagnosticCode::RequirementPartiallySatisfied:
                phrase = Localization::Pick(
                    " parcialmente satisfecho: ", " partially met: ",
                    " partiellement satisfaite : ",
                    " parcialmente atendido: ", " teilweise erfüllt: " );
                break;
            case DiagnosticCode::RequirementUnavailable:
            case DiagnosticCode::OptionalRequirementMissing:
                phrase = Localization::Pick(
                    " no disponible: ", " unavailable: ", " indisponible : ",
                    " indisponível: ", " nicht verfügbar: " );
                break;
            case DiagnosticCode::RequirementNotApplicable:
                phrase = Localization::Pick(
                    " no aplica en esta plataforma: ",
                    " not applicable on this platform: ",
                    " non applicable sur cette plateforme : ",
                    " não se aplica nesta plataforma: ",
                    " auf dieser Plattform nicht anwendbar: " );
                break;
            case DiagnosticCode::RequirementMissing:
                phrase = Localization::Pick(
                    " faltante: ", " missing: ", " manquante : ",
                    " ausente: ", " fehlt: " );
                break;
            case DiagnosticCode::RequirementDisabled:
                phrase = Localization::Pick(
                    " deshabilitado: ", " disabled: ", " désactivée : ",
                    " desativado: ", " deaktiviert: " );
                break;
            case DiagnosticCode::RequirementUnusable:
                phrase = Localization::Pick(
                    " no utilizable: ", " unusable: ", " inutilisable : ",
                    " inutilizável: ", " nicht verwendbar: " );
                break;
            case DiagnosticCode::RequirementAmbiguous:
                phrase = Localization::Pick(
                    " ambiguo: ", " ambiguous: ", " ambiguë : ",
                    " ambíguo: ", " mehrdeutig: " );
                break;
            default:
                phrase = ": ";
                break;
            }
            return label + phrase + token + suffix;
        }

        CompatibilityDiagnostic MakeDiagnostic(
            DiagnosticCode code, DiagnosticSeverity severity,
            const std::string& sourceMod, const std::string& declaringMod,
            const ModDeclaration* declaration, bool optional,
            unsigned int depth, const std::string& path )
        {
            CompatibilityDiagnostic diagnostic;
            diagnostic.code = code;
            diagnostic.severity = severity;
            diagnostic.sourceMod = sourceMod;
            diagnostic.declaringMod = declaringMod;
            if( declaration != NULL )
            {
                diagnostic.hasDeclaration = true;
                diagnostic.declaration = *declaration;
            }
            diagnostic.optional = optional;
            diagnostic.depth = depth;
            diagnostic.path = path;
            return diagnostic;
        }

        void AddUniqueDeclaration(
            std::vector< const ModDeclaration* >& out,
            std::set< std::string >& seen, const ModDeclaration& declaration )
        {
            if( declaration.value.empty() )
            {
                return;
            }
            const std::string key = PathUtils::ToLowerAscii( declaration.value );
            if( !seen.insert( key ).second )
            {
                return;
            }
            out.push_back( &declaration );
        }

        std::vector< std::string > BuildHackChain(
            const HackResolution& resolution, const HackRequirement& requirement )
        {
            std::vector< std::string > chain;
            std::set< std::string > guard;
            std::string currentId = requirement.id;
            while( !currentId.empty() && guard.insert( currentId ).second )
            {
                chain.push_back( currentId );
                const HackRequirement* current = resolution.Find( currentId );
                if( current == NULL )
                {
                    break;
                }
                currentId = current->parent;
            }
            std::reverse( chain.begin(), chain.end() );
            return chain;
        }

        bool SameDeclaration( const ModDeclaration& a,
                              const ModDeclaration& b )
        {
            return a.kind == b.kind && a.value == b.value &&
                   a.section == b.section &&
                   a.sectionIndex == b.sectionIndex;
        }

        bool DiagnosticLess( const CompatibilityDiagnostic& a,
                             const CompatibilityDiagnostic& b )
        {
            if( a.sourceMod != b.sourceMod ) return a.sourceMod < b.sourceMod;
            if( a.code != b.code )
                return static_cast< int >( a.code ) < static_cast< int >( b.code );
            if( a.severity != b.severity )
                return static_cast< int >( a.severity ) <
                       static_cast< int >( b.severity );
            if( a.declaringMod != b.declaringMod )
                return a.declaringMod < b.declaringMod;
            if( a.relatedMod != b.relatedMod )
                return a.relatedMod < b.relatedMod;
            if( a.relatedHack != b.relatedHack )
                return a.relatedHack < b.relatedHack;
            if( a.hasDeclaration != b.hasDeclaration )
                return a.hasDeclaration < b.hasDeclaration;
            if( a.hasDeclaration )
            {
                if( a.declaration.kind != b.declaration.kind )
                    return static_cast< int >( a.declaration.kind ) <
                           static_cast< int >( b.declaration.kind );
                if( a.declaration.value != b.declaration.value )
                    return a.declaration.value < b.declaration.value;
                if( a.declaration.section != b.declaration.section )
                    return a.declaration.section < b.declaration.section;
                if( a.declaration.sectionIndex != b.declaration.sectionIndex )
                    return a.declaration.sectionIndex <
                           b.declaration.sectionIndex;
            }
            if( a.optional != b.optional ) return a.optional < b.optional;
            if( a.depth != b.depth ) return a.depth < b.depth;
            if( a.path != b.path ) return a.path < b.path;
            if( a.relatedMods != b.relatedMods )
                return a.relatedMods < b.relatedMods;
            if( a.message != b.message ) return a.message < b.message;
            return false;
        }

        bool SameDiagnostic( const CompatibilityDiagnostic& a,
                             const CompatibilityDiagnostic& b )
        {
            if( a.code != b.code || a.severity != b.severity ||
                a.sourceMod != b.sourceMod ||
                a.declaringMod != b.declaringMod ||
                a.relatedMod != b.relatedMod ||
                a.relatedHack != b.relatedHack ||
                a.hasDeclaration != b.hasDeclaration ||
                a.optional != b.optional || a.depth != b.depth ||
                a.path != b.path || a.relatedMods != b.relatedMods ||
                a.message != b.message )
            {
                return false;
            }
            if( a.hasDeclaration && !SameDeclaration( a.declaration,
                                                     b.declaration ) )
            {
                return false;
            }
            return true;
        }

        class TarjanScc
        {
        public:
            explicit TarjanScc( const std::vector< std::vector< std::size_t > >& adj )
                : m_Adj( adj ),
                  m_Index( adj.size(), -1 ),
                  m_Low( adj.size(), 0 ),
                  m_OnStack( adj.size(), false ),
                  m_NextIndex( 0 )
            {
            }

            void Run( const std::vector< std::size_t >& order )
            {
                for( std::size_t i = 0; i < order.size(); ++i )
                {
                    if( m_Index[ order[ i ] ] == -1 )
                    {
                        Visit( order[ i ] );
                    }
                }
            }

            const std::vector< std::vector< std::size_t > >& Components() const
            {
                return m_Components;
            }

        private:
            void Visit( std::size_t v )
            {
                m_Index[ v ] = m_NextIndex;
                m_Low[ v ] = m_NextIndex;
                ++m_NextIndex;
                m_Stack.push_back( v );
                m_OnStack[ v ] = true;

                const std::vector< std::size_t >& edges = m_Adj[ v ];
                for( std::size_t i = 0; i < edges.size(); ++i )
                {
                    const std::size_t w = edges[ i ];
                    if( m_Index[ w ] == -1 )
                    {
                        Visit( w );
                        if( m_Low[ w ] < m_Low[ v ] )
                        {
                            m_Low[ v ] = m_Low[ w ];
                        }
                    }
                    else if( m_OnStack[ w ] && m_Index[ w ] < m_Low[ v ] )
                    {
                        m_Low[ v ] = m_Index[ w ];
                    }
                }

                if( m_Low[ v ] == m_Index[ v ] )
                {
                    std::vector< std::size_t > component;
                    while( !m_Stack.empty() )
                    {
                        const std::size_t w = m_Stack.back();
                        m_Stack.pop_back();
                        m_OnStack[ w ] = false;
                        component.push_back( w );
                        if( w == v )
                        {
                            break;
                        }
                    }
                    m_Components.push_back( component );
                }
            }

            const std::vector< std::vector< std::size_t > >& m_Adj;
            std::vector< int > m_Index;
            std::vector< int > m_Low;
            std::vector< bool > m_OnStack;
            std::vector< std::size_t > m_Stack;
            int m_NextIndex;
            std::vector< std::vector< std::size_t > > m_Components;
        };

        class EngineImpl
        {
        public:
            EngineImpl( const std::vector< CompatibilityInputMod >& mods,
                        const HackRegistry& catalog )
                : m_Mods( mods ),
                  m_Catalog( catalog ),
                  m_Reports( mods.size() ),
                  m_Normalized( mods.size() )
            {
                BuildNormalized();
            }

            CompatibilityReport Run()
            {
                for( std::size_t i = 0; i < m_Mods.size(); ++i )
                {
                    std::set< std::size_t > expandedMods;
                    expandedMods.insert( i );
                    std::set< std::string > cyclesSeen;
                    std::vector< std::size_t > path( 1, i );
                    ProcessRequiredModsForSource( i, i, path, expandedMods,
                                                  cyclesSeen );
                    ProcessRequiredHacksForSource( i, i, path, cyclesSeen );
                    ProcessOptionalHacksForSource( i, i, path, cyclesSeen );
                    ProcessOptionalModsForSource( i, i, path, cyclesSeen );
                }
                EvaluateConflicts();
                DetectModCycles();
                SortAndDeduplicate();

                CompatibilityReport report;
                report.mods = m_Reports;
                return report;
            }

        private:
            struct NormalizedMod
            {
                std::vector< const ModDeclaration* > requiredMods;
                std::vector< const ModDeclaration* > optionalMods;
                std::vector< const ModDeclaration* > requiredHacks;
                std::vector< const ModDeclaration* > optionalHacks;
                std::vector< const ModDeclaration* > conflictingMods;
                std::vector< const ModDeclaration* > conflictingHacks;
            };

            struct ConflictPair
            {
                std::vector< const ModDeclaration* > fromLower;
                std::vector< const ModDeclaration* > fromHigher;
            };

            void BuildNormalized()
            {
                for( std::size_t i = 0; i < m_Mods.size(); ++i )
                {
                    m_Reports[ i ].fileName = m_Mods[ i ].fileName;
                    NormalizedMod& normalized = m_Normalized[ i ];
                    std::set< std::string > seenRequiredMods;
                    std::set< std::string > seenOptionalMods;
                    std::set< std::string > seenRequiredHacks;
                    std::set< std::string > seenOptionalHacks;
                    std::set< std::string > seenConflictingMods;
                    std::set< std::string > seenConflictingHacks;
                    const std::vector< ModDeclaration >& declarations =
                        m_Mods[ i ].metadata.declarations;
                    for( std::size_t j = 0; j < declarations.size(); ++j )
                    {
                        const ModDeclaration& declaration = declarations[ j ];
                        switch( declaration.kind )
                        {
                        case ModDeclarationKind::RequiredMod:
                        case ModDeclarationKind::RequiredFramework:
                            AddUniqueDeclaration( normalized.requiredMods,
                                                  seenRequiredMods,
                                                  declaration );
                            break;
                        case ModDeclarationKind::OptionalFramework:
                            AddUniqueDeclaration( normalized.optionalMods,
                                                  seenOptionalMods,
                                                  declaration );
                            break;
                        case ModDeclarationKind::RequiredHack:
                            AddUniqueDeclaration( normalized.requiredHacks,
                                                  seenRequiredHacks,
                                                  declaration );
                            break;
                        case ModDeclarationKind::OptionalHack:
                            AddUniqueDeclaration( normalized.optionalHacks,
                                                  seenOptionalHacks,
                                                  declaration );
                            break;
                        case ModDeclarationKind::ConflictingMod:
                            AddUniqueDeclaration( normalized.conflictingMods,
                                                  seenConflictingMods,
                                                  declaration );
                            break;
                        case ModDeclarationKind::ConflictingHack:
                            AddUniqueDeclaration( normalized.conflictingHacks,
                                                  seenConflictingHacks,
                                                  declaration );
                            break;
                        default:
                            break;
                        }
                    }
                }
            }

            std::vector< std::size_t > FindModCandidates(
                const std::string& token ) const
            {
                std::vector< std::size_t > candidates;
                for( std::size_t i = 0; i < m_Mods.size(); ++i )
                {
                    if( MatchesModToken( token, m_Mods[ i ] ) )
                    {
                        candidates.push_back( i );
                    }
                }
                std::sort( candidates.begin(), candidates.end(),
                    [ this ]( std::size_t a, std::size_t b ) {
                        return FileNameLess( m_Mods[ a ].fileName,
                                             m_Mods[ b ].fileName );
                    } );
                return candidates;
            }

            std::vector< std::string > CandidateNames(
                const std::vector< std::size_t >& candidates ) const
            {
                std::vector< std::string > names;
                names.reserve( candidates.size() );
                for( std::size_t i = 0; i < candidates.size(); ++i )
                {
                    names.push_back( m_Mods[ candidates[ i ] ].fileName );
                }
                return names;
            }

            std::string JoinModPath(
                const std::vector< std::size_t >& modPath ) const
            {
                std::vector< std::string > names;
                names.reserve( modPath.size() );
                for( std::size_t i = 0; i < modPath.size(); ++i )
                {
                    names.push_back( m_Mods[ modPath[ i ] ].fileName );
                }
                return JoinNames( names, " -> " );
            }

            void AddHackRequirementDiagnostics(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const ModDeclaration& declaration, bool optional,
                const std::vector< std::size_t >& modPath,
                std::set< std::string >& cyclesSeen )
            {
                if( declaration.value.empty() )
                {
                    return;
                }
                const std::string sourceName = m_Mods[ sourceIdx ].fileName;
                const std::string declaringName =
                    m_Mods[ declaringIdx ].fileName;
                std::vector< std::string > declared( 1, declaration.value );
                const HackResolution resolution =
                    m_Catalog.Resolve( declared );
                for( std::size_t i = 0;
                     i < resolution.requirements.size(); ++i )
                {
                    const HackRequirement& requirement =
                        resolution.requirements[ i ];
                    const HackRegistry::Entry* entry =
                        m_Catalog.Find( requirement.id );
                    const std::vector< std::string > chain =
                        BuildHackChain( resolution, requirement );
                    std::string path = JoinModPath( modPath );
                    if( !path.empty() )
                    {
                        path += " -> ";
                    }
                    path += JoinNames( chain, " -> " );
                    const unsigned int depth = static_cast< unsigned int >(
                        ( modPath.size() - 1 ) + ( chain.size() - 1 ) );

                    DiagnosticCode code =
                        DiagnosticCode::RequirementMissing;
                    DiagnosticSeverity severity = DiagnosticSeverity::Error;
                    std::string relatedHack;
                    if( entry == NULL )
                    {
                        if( optional )
                        {
                            code = DiagnosticCode::OptionalRequirementMissing;
                            severity = DiagnosticSeverity::Info;
                        }
                    }
                    else
                    {
                        relatedHack = entry->id;
                        switch( entry->status )
                        {
                        case CapabilityStatus::Supported:
                            code = DiagnosticCode::RequirementSatisfied;
                            severity = DiagnosticSeverity::Info;
                            break;
                        case CapabilityStatus::Partial:
                            code = DiagnosticCode::RequirementPartiallySatisfied;
                            severity = optional ? DiagnosticSeverity::Info
                                                : DiagnosticSeverity::Warning;
                            break;
                        case CapabilityStatus::Unsupported:
                            if( optional )
                            {
                                code =
                                    DiagnosticCode::OptionalRequirementMissing;
                                severity = DiagnosticSeverity::Info;
                            }
                            else
                            {
                                code = DiagnosticCode::RequirementUnavailable;
                                severity = DiagnosticSeverity::Error;
                            }
                            break;
                        case CapabilityStatus::NotApplicable:
                            code = DiagnosticCode::RequirementNotApplicable;
                            severity = DiagnosticSeverity::Info;
                            break;
                        }
                    }
                    CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                        code, severity, sourceName, declaringName,
                        &declaration, optional, depth, path );
                    diagnostic.relatedHack = relatedHack;
                    diagnostic.message = RequirementMessage(
                        code, optional, declaration.value, relatedHack );
                    m_Reports[ sourceIdx ].diagnostics.push_back( diagnostic );
                }

                for( std::size_t i = 0; i < resolution.cycles.size(); ++i )
                {
                    const std::string cycle = resolution.cycles[ i ];
                    const std::string key =
                        ( optional ? "optional:" : "required:" ) + cycle;
                    if( !cyclesSeen.insert( key ).second )
                    {
                        continue;
                    }
                    std::string path = JoinModPath( modPath );
                    if( !path.empty() )
                    {
                        path += " -> ";
                    }
                    path += cycle;
                    CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                        DiagnosticCode::DependencyCycle,
                        optional ? DiagnosticSeverity::Warning
                                 : DiagnosticSeverity::Error,
                        sourceName, declaringName, &declaration, optional,
                        static_cast< unsigned int >( modPath.size() - 1 ),
                        path );
                    diagnostic.message = std::string( optional
                        ? Localization::Pick(
                            "Ciclo opcional de dependencias de hack: ",
                            "Optional hack dependency cycle: ",
                            "Cycle optionnel de dépendances de hack : ",
                            "Ciclo opcional de dependências de hack: ",
                            "Optionale Hack-Abhängigkeitsschleife: " )
                        : Localization::Pick(
                            "Ciclo de dependencias de hack: ",
                            "Hack dependency cycle: ",
                            "Cycle de dépendances de hack : ",
                            "Ciclo de dependências de hack: ",
                            "Hack-Abhängigkeitsschleife: " ) ) + cycle;
                    m_Reports[ sourceIdx ].diagnostics.push_back( diagnostic );
                }
            }

            int AddModRequirementDiagnostic(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const ModDeclaration& declaration, bool optional,
                const std::vector< std::size_t >& modPath,
                bool allowHackFallback,
                std::set< std::string >& cyclesSeen )
            {
                const std::string sourceName = m_Mods[ sourceIdx ].fileName;
                const std::string declaringName =
                    m_Mods[ declaringIdx ].fileName;
                const std::vector< std::size_t > candidates =
                    FindModCandidates( declaration.value );
                const unsigned int depth = static_cast< unsigned int >(
                    modPath.size() - 1 );
                std::string path = JoinModPath( modPath );
                path += " -> " + declaration.value;

                if( candidates.size() > 1 )
                {
                    CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                        DiagnosticCode::RequirementAmbiguous,
                        optional ? DiagnosticSeverity::Warning
                                 : DiagnosticSeverity::Error,
                        sourceName, declaringName, &declaration, optional,
                        depth, path );
                    diagnostic.relatedMods = CandidateNames( candidates );
                    diagnostic.message = std::string( optional
                        ? Localization::Pick(
                            "Referencia opcional ambigua para '",
                            "Ambiguous optional reference for '",
                            "Référence optionnelle ambiguë pour '",
                            "Referência opcional ambígua para '",
                            "Mehrdeutige optionale Referenz für '" )
                        : Localization::Pick(
                            "Referencia ambigua para '",
                            "Ambiguous reference for '",
                            "Référence ambiguë pour '",
                            "Referência ambígua para '",
                            "Mehrdeutige Referenz für '" ) ) +
                        declaration.value +
                        Localization::Pick( "': ", "': ", "' : ", "': ",
                                            "': " ) +
                        JoinNames( diagnostic.relatedMods, ", " );
                    m_Reports[ sourceIdx ].diagnostics.push_back( diagnostic );
                    return -1;
                }

                if( candidates.empty() )
                {
                    if( allowHackFallback )
                    {
                        AddHackRequirementDiagnostics( sourceIdx,
                                                       declaringIdx,
                                                       declaration,
                                                       optional, modPath,
                                                       cyclesSeen );
                        return -1;
                    }
                    const DiagnosticCode code =
                        optional ? DiagnosticCode::OptionalRequirementMissing
                                 : DiagnosticCode::RequirementMissing;
                    const DiagnosticSeverity severity =
                        optional ? DiagnosticSeverity::Info
                                 : DiagnosticSeverity::Error;
                    CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                        code, severity, sourceName, declaringName,
                        &declaration, optional, depth, path );
                    diagnostic.message = RequirementMessage(
                        code, optional, declaration.value, std::string() );
                    m_Reports[ sourceIdx ].diagnostics.push_back( diagnostic );
                    return -1;
                }

                const std::size_t target = candidates[ 0 ];
                if( std::find( modPath.begin(), modPath.end(), target ) !=
                    modPath.end() )
                {
                    // Cycle; the SCC pass reports it separately.
                    return -1;
                }

                const std::string targetName = m_Mods[ target ].fileName;
                DiagnosticCode code = DiagnosticCode::RequirementSatisfied;
                DiagnosticSeverity severity = DiagnosticSeverity::Info;
                if( optional )
                {
                    if( !m_Mods[ target ].valid ||
                        !m_Mods[ target ].enabled )
                    {
                        code = DiagnosticCode::OptionalRequirementMissing;
                    }
                }
                else if( !m_Mods[ target ].valid )
                {
                    code = DiagnosticCode::RequirementUnusable;
                    severity = DiagnosticSeverity::Error;
                }
                else if( !m_Mods[ target ].enabled )
                {
                    code = DiagnosticCode::RequirementDisabled;
                    severity = DiagnosticSeverity::Error;
                }
                path = JoinModPath( modPath ) + " -> " + targetName;
                CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                    code, severity, sourceName, declaringName,
                    &declaration, optional, depth, path );
                diagnostic.relatedMod = targetName;
                diagnostic.message = RequirementMessage(
                    code, optional, declaration.value, targetName );
                m_Reports[ sourceIdx ].diagnostics.push_back( diagnostic );
                return static_cast< int >( target );
            }

            void ProcessRequiredModsForSource(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const std::vector< std::size_t >& path,
                std::set< std::size_t >& expandedMods,
                std::set< std::string >& cyclesSeen )
            {
                const std::vector< const ModDeclaration* >& declarations =
                    m_Normalized[ declaringIdx ].requiredMods;
                for( std::size_t i = 0; i < declarations.size(); ++i )
                {
                    const ModDeclaration& declaration = *declarations[ i ];
                    const bool allowHackFallback =
                        declaration.kind == ModDeclarationKind::RequiredMod;
                    const int target = AddModRequirementDiagnostic(
                        sourceIdx, declaringIdx, declaration, false, path,
                        allowHackFallback, cyclesSeen );
                    if( target < 0 )
                    {
                        continue;
                    }
                    const std::size_t targetIndex =
                        static_cast< std::size_t >( target );
                    if( !m_Mods[ targetIndex ].valid )
                    {
                        continue;
                    }
                    if( !expandedMods.insert( targetIndex ).second )
                    {
                        continue;
                    }
                    std::vector< std::size_t > nextPath( path );
                    nextPath.push_back( targetIndex );
                    ProcessRequiredModsForSource( sourceIdx, targetIndex,
                                                  nextPath, expandedMods,
                                                  cyclesSeen );
                    ProcessRequiredHacksForSource( sourceIdx, targetIndex,
                                                   nextPath, cyclesSeen );
                }
            }

            void ProcessRequiredHacksForSource(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const std::vector< std::size_t >& modPath,
                std::set< std::string >& cyclesSeen )
            {
                const std::vector< const ModDeclaration* >& declarations =
                    m_Normalized[ declaringIdx ].requiredHacks;
                for( std::size_t i = 0; i < declarations.size(); ++i )
                {
                    AddHackRequirementDiagnostics( sourceIdx, declaringIdx,
                                                  *declarations[ i ], false,
                                                  modPath, cyclesSeen );
                }
            }

            void ProcessOptionalHacksForSource(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const std::vector< std::size_t >& modPath,
                std::set< std::string >& cyclesSeen )
            {
                const std::vector< const ModDeclaration* >& declarations =
                    m_Normalized[ declaringIdx ].optionalHacks;
                for( std::size_t i = 0; i < declarations.size(); ++i )
                {
                    AddHackRequirementDiagnostics( sourceIdx, declaringIdx,
                                                  *declarations[ i ], true,
                                                  modPath, cyclesSeen );
                }
            }

            void ProcessOptionalModsForSource(
                std::size_t sourceIdx, std::size_t declaringIdx,
                const std::vector< std::size_t >& modPath,
                std::set< std::string >& cyclesSeen )
            {
                const std::vector< const ModDeclaration* >& declarations =
                    m_Normalized[ declaringIdx ].optionalMods;
                for( std::size_t i = 0; i < declarations.size(); ++i )
                {
                    AddModRequirementDiagnostic( sourceIdx, declaringIdx,
                                                *declarations[ i ], true,
                                                modPath, false, cyclesSeen );
                }
            }

            void AddActiveConflictForSide(
                std::size_t selfIdx, std::size_t otherIdx,
                const std::vector< const ModDeclaration* >& own,
                const std::vector< const ModDeclaration* >& other )
            {
                const ModDeclaration* declaration = NULL;
                std::string declaringName;
                if( !own.empty() )
                {
                    declaration = own[ 0 ];
                    declaringName = m_Mods[ selfIdx ].fileName;
                }
                else if( !other.empty() )
                {
                    declaration = other[ 0 ];
                    declaringName = m_Mods[ otherIdx ].fileName;
                }
                if( declaration == NULL )
                {
                    return;
                }
                const std::string selfName = m_Mods[ selfIdx ].fileName;
                const std::string otherName = m_Mods[ otherIdx ].fileName;
                CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                    DiagnosticCode::ModConflict, DiagnosticSeverity::Warning,
                    selfName, declaringName, declaration, false, 0,
                    std::string() );
                diagnostic.relatedMod = otherName;
                diagnostic.message =
                    std::string( Localization::Pick(
                        "Conflicto declarado entre mods: ",
                        "Declared conflict between mods: ",
                        "Conflit déclaré entre mods : ",
                        "Conflito declarado entre mods: ",
                        "Gemeldeter Konflikt zwischen Mods: " ) ) +
                    selfName +
                    Localization::Pick( " y ", " and ", " et ", " e ",
                                        " und " ) +
                    otherName + ".";
                m_Reports[ selfIdx ].diagnostics.push_back( diagnostic );
            }

            void EvaluateConflicts()
            {
                std::map< std::pair< std::size_t, std::size_t >, ConflictPair >
                    activePairs;
                for( std::size_t i = 0; i < m_Mods.size(); ++i )
                {
                    const std::vector< const ModDeclaration* >& declarations =
                        m_Normalized[ i ].conflictingMods;
                    for( std::size_t d = 0; d < declarations.size(); ++d )
                    {
                        const ModDeclaration& declaration = *declarations[ d ];
                        const std::vector< std::size_t > candidates =
                            FindModCandidates( declaration.value );
                        std::string path =
                            m_Mods[ i ].fileName + " -> " + declaration.value;
                        if( candidates.size() > 1 )
                        {
                            CompatibilityDiagnostic diagnostic =
                                MakeDiagnostic(
                                    DiagnosticCode::ConflictReferenceAmbiguous,
                                    DiagnosticSeverity::Warning,
                                    m_Mods[ i ].fileName,
                                    m_Mods[ i ].fileName, &declaration,
                                    false, 0, path );
                            diagnostic.relatedMods =
                                CandidateNames( candidates );
                            diagnostic.message =
                                std::string( Localization::Pick(
                                    "Referencia de conflicto ambigua para '",
                                    "Ambiguous conflict reference for '",
                                    "Référence de conflit ambiguë pour '",
                                    "Referência de conflito ambígua para '",
                                    "Mehrdeutige Konflikt-Referenz für '" ) ) +
                                declaration.value +
                                Localization::Pick( "': ", "': ", "' : ",
                                                    "': ", "': " ) +
                                JoinNames( diagnostic.relatedMods, ", " );
                            m_Reports[ i ].diagnostics.push_back( diagnostic );
                            continue;
                        }
                        if( candidates.empty() )
                        {
                            CompatibilityDiagnostic diagnostic =
                                MakeDiagnostic(
                                    DiagnosticCode::ConflictReferenceMissing,
                                    DiagnosticSeverity::Warning,
                                    m_Mods[ i ].fileName,
                                    m_Mods[ i ].fileName, &declaration,
                                    false, 0, path );
                            diagnostic.message =
                                std::string( Localization::Pick(
                                    "Referencia de conflicto a mod inexistente: ",
                                    "Conflict reference to nonexistent mod: ",
                                    "Référence de conflit vers un mod inexistant : ",
                                    "Referência de conflito para mod inexistente: ",
                                    "Konflikt-Referenz auf nicht vorhandenen Mod: " ) ) +
                                declaration.value + ".";
                            m_Reports[ i ].diagnostics.push_back( diagnostic );
                            continue;
                        }
                        const std::size_t target = candidates[ 0 ];
                        if( target == i )
                        {
                            continue;
                        }
                        if( !m_Mods[ i ].valid || !m_Mods[ target ].valid ||
                            !m_Mods[ i ].enabled ||
                            !m_Mods[ target ].enabled )
                        {
                            continue;
                        }
                        const std::size_t lower =
                            i < target ? i : target;
                        const std::size_t higher =
                            i < target ? target : i;
                        ConflictPair& pair =
                            activePairs[ std::make_pair( lower, higher ) ];
                        if( i == lower )
                        {
                            pair.fromLower.push_back( &declaration );
                        }
                        else
                        {
                            pair.fromHigher.push_back( &declaration );
                        }
                    }
                }

                for( std::map< std::pair< std::size_t, std::size_t >,
                                  ConflictPair >::const_iterator it =
                         activePairs.begin();
                     it != activePairs.end(); ++it )
                {
                    const std::size_t lower = it->first.first;
                    const std::size_t higher = it->first.second;
                    AddActiveConflictForSide( lower, higher,
                                              it->second.fromLower,
                                              it->second.fromHigher );
                    AddActiveConflictForSide( higher, lower,
                                              it->second.fromHigher,
                                              it->second.fromLower );
                }

                for( std::size_t i = 0; i < m_Mods.size(); ++i )
                {
                    const std::vector< const ModDeclaration* >& declarations =
                        m_Normalized[ i ].conflictingHacks;
                    for( std::size_t d = 0; d < declarations.size(); ++d )
                    {
                        const ModDeclaration& declaration = *declarations[ d ];
                        const HackRegistry::Entry* entry =
                            m_Catalog.Find( declaration.value );
                        std::string path =
                            m_Mods[ i ].fileName + " -> " + declaration.value;
                        if( entry == NULL )
                        {
                            CompatibilityDiagnostic diagnostic =
                                MakeDiagnostic(
                                    DiagnosticCode::ConflictReferenceMissing,
                                    DiagnosticSeverity::Warning,
                                    m_Mods[ i ].fileName,
                                    m_Mods[ i ].fileName, &declaration,
                                    false, 0, path );
                            diagnostic.message =
                                std::string( Localization::Pick(
                                    "Referencia de conflicto a hack inexistente: ",
                                    "Conflict reference to nonexistent hack: ",
                                    "Référence de conflit vers un hack inexistant : ",
                                    "Referência de conflito para hack inexistente: ",
                                    "Konflikt-Referenz auf nicht vorhandenen Hack: " ) ) +
                                declaration.value + ".";
                            m_Reports[ i ].diagnostics.push_back( diagnostic );
                            continue;
                        }
                        CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                            DiagnosticCode::HackConflict,
                            DiagnosticSeverity::Warning,
                            m_Mods[ i ].fileName, m_Mods[ i ].fileName,
                            &declaration, false, 0, path );
                        diagnostic.relatedHack = entry->id;
                        diagnostic.message =
                            std::string( Localization::Pick(
                                "Conflicto declarado con hack: ",
                                "Declared conflict with hack: ",
                                "Conflit déclaré avec le hack : ",
                                "Conflito declarado com hack: ",
                                "Gemeldeter Konflikt mit Hack: " ) ) +
                            entry->id + ".";
                        m_Reports[ i ].diagnostics.push_back( diagnostic );
                    }
                }
            }

            void DetectModCycles()
            {
                const std::size_t count = m_Mods.size();
                std::vector< std::vector< std::size_t > > adjacency( count );
                for( std::size_t i = 0; i < count; ++i )
                {
                    const std::vector< const ModDeclaration* >& declarations =
                        m_Normalized[ i ].requiredMods;
                    for( std::size_t d = 0; d < declarations.size(); ++d )
                    {
                        const std::vector< std::size_t > candidates =
                            FindModCandidates( declarations[ d ]->value );
                        if( candidates.size() == 1 )
                        {
                            adjacency[ i ].push_back( candidates[ 0 ] );
                        }
                    }
                    std::sort( adjacency[ i ].begin(), adjacency[ i ].end(),
                        [ this ]( std::size_t a, std::size_t b ) {
                            return FileNameLess( m_Mods[ a ].fileName,
                                                 m_Mods[ b ].fileName );
                        } );
                    adjacency[ i ].erase(
                        std::unique( adjacency[ i ].begin(),
                                     adjacency[ i ].end() ),
                        adjacency[ i ].end() );
                }

                std::vector< std::size_t > order( count );
                for( std::size_t i = 0; i < count; ++i )
                {
                    order[ i ] = i;
                }
                std::sort( order.begin(), order.end(),
                    [ this ]( std::size_t a, std::size_t b ) {
                        return FileNameLess( m_Mods[ a ].fileName,
                                             m_Mods[ b ].fileName );
                    } );

                TarjanScc tarjan( adjacency );
                tarjan.Run( order );
                std::vector< std::vector< std::size_t > > components =
                    tarjan.Components();
                for( std::size_t c = 0; c < components.size(); ++c )
                {
                    std::vector< std::size_t >& component = components[ c ];
                    std::sort( component.begin(), component.end(),
                        [ this ]( std::size_t a, std::size_t b ) {
                            return FileNameLess( m_Mods[ a ].fileName,
                                                 m_Mods[ b ].fileName );
                        } );
                }
                std::sort( components.begin(), components.end(),
                    [ this ]( const std::vector< std::size_t >& a,
                              const std::vector< std::size_t >& b ) {
                        if( a.empty() || b.empty() )
                            return !a.empty();
                        return FileNameLess( m_Mods[ a[ 0 ] ].fileName,
                                             m_Mods[ b[ 0 ] ].fileName );
                    } );

                for( std::size_t c = 0; c < components.size(); ++c )
                {
                    const std::vector< std::size_t >& component = components[ c ];
                    bool cyclic = component.size() > 1;
                    if( component.size() == 1 )
                    {
                        const std::size_t v = component[ 0 ];
                        cyclic = std::find( adjacency[ v ].begin(),
                                            adjacency[ v ].end(), v ) !=
                                 adjacency[ v ].end();
                    }
                    if( !cyclic )
                    {
                        continue;
                    }

                    std::set< std::size_t > members( component.begin(),
                                                    component.end() );
                    std::vector< std::string > names;
                    for( std::size_t i = 0; i < component.size(); ++i )
                    {
                        names.push_back( m_Mods[ component[ i ] ].fileName );
                    }
                    std::string path = JoinNames( names, " -> " ) +
                                       " -> " + names[ 0 ];

                    for( std::size_t m = 0; m < component.size(); ++m )
                    {
                        const std::size_t v = component[ m ];
                        std::size_t next = v;
                        for( std::size_t e = 0; e < adjacency[ v ].size(); ++e )
                        {
                            if( members.find( adjacency[ v ][ e ] ) !=
                                members.end() )
                            {
                                next = adjacency[ v ][ e ];
                                break;
                            }
                        }
                        const ModDeclaration* declaration = NULL;
                        const std::vector< const ModDeclaration* >& declarations =
                            m_Normalized[ v ].requiredMods;
                        for( std::size_t d = 0; d < declarations.size(); ++d )
                        {
                            const std::vector< std::size_t > candidates =
                                FindModCandidates( declarations[ d ]->value );
                            if( candidates.size() == 1 &&
                                candidates[ 0 ] == next )
                            {
                                declaration = declarations[ d ];
                                break;
                            }
                        }
                        CompatibilityDiagnostic diagnostic = MakeDiagnostic(
                            DiagnosticCode::DependencyCycle,
                            DiagnosticSeverity::Error,
                            m_Mods[ v ].fileName, m_Mods[ v ].fileName,
                            declaration, false, 0, path );
                        diagnostic.relatedMod = m_Mods[ next ].fileName;
                        diagnostic.relatedMods = names;
                        diagnostic.message =
                            std::string( Localization::Pick(
                                "Ciclo de dependencias entre mods: ",
                                "Mod dependency cycle: ",
                                "Cycle de dépendances entre mods : ",
                                "Ciclo de dependências entre mods: ",
                                "Mod-Abhängigkeitsschleife: " ) ) + path;
                        m_Reports[ v ].diagnostics.push_back( diagnostic );
                    }
                }
            }

            void SortAndDeduplicate()
            {
                for( std::size_t i = 0; i < m_Reports.size(); ++i )
                {
                    std::vector< CompatibilityDiagnostic >& diagnostics =
                        m_Reports[ i ].diagnostics;
                    std::sort( diagnostics.begin(), diagnostics.end(),
                               DiagnosticLess );
                    diagnostics.erase(
                        std::unique( diagnostics.begin(), diagnostics.end(),
                                    SameDiagnostic ),
                        diagnostics.end() );
                }
                std::sort( m_Reports.begin(), m_Reports.end(),
                    []( const ModCompatibilityReport& a,
                        const ModCompatibilityReport& b ) {
                        return FileNameLess( a.fileName, b.fileName );
                    } );
            }

            const std::vector< CompatibilityInputMod >& m_Mods;
            const HackRegistry& m_Catalog;
            std::vector< ModCompatibilityReport > m_Reports;
            std::vector< NormalizedMod > m_Normalized;
        };
    }

    bool ModCompatibilityReport::HasCode( DiagnosticCode code ) const
    {
        for( std::size_t i = 0; i < diagnostics.size(); ++i )
        {
            if( diagnostics[ i ].code == code )
            {
                return true;
            }
        }
        return false;
    }

    bool ModCompatibilityReport::HasSeverity(
        DiagnosticSeverity severity ) const
    {
        for( std::size_t i = 0; i < diagnostics.size(); ++i )
        {
            if( diagnostics[ i ].severity == severity )
            {
                return true;
            }
        }
        return false;
    }

    const ModCompatibilityReport* CompatibilityReport::Find(
        const std::string& fileName ) const
    {
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            if( SameName( mods[ i ].fileName, fileName ) )
            {
                return &mods[ i ];
            }
        }
        return NULL;
    }

    bool CompatibilityReport::HasCode( DiagnosticCode code ) const
    {
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            if( mods[ i ].HasCode( code ) )
            {
                return true;
            }
        }
        return false;
    }

    bool CompatibilityReport::HasSeverity( DiagnosticSeverity severity ) const
    {
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            if( mods[ i ].HasSeverity( severity ) )
            {
                return true;
            }
        }
        return false;
    }

    CompatibilityEngine::CompatibilityEngine( const HackRegistry& catalog )
        : m_Catalog( catalog )
    {
    }

    CompatibilityReport CompatibilityEngine::Evaluate(
        const std::vector< CompatibilityInputMod >& mods ) const
    {
        EngineImpl engine( mods, m_Catalog );
        return engine.Run();
    }

    CompatibilityReport CompatibilityEngine::Evaluate(
        const std::vector< ModInfo >& mods ) const
    {
        std::vector< CompatibilityInputMod > inputs;
        inputs.reserve( mods.size() );
        for( std::size_t i = 0; i < mods.size(); ++i )
        {
            CompatibilityInputMod input;
            input.fileName = mods[ i ].fileName;
            input.enabled = mods[ i ].enabled;
            input.valid = mods[ i ].valid;
            input.metadata = mods[ i ].metadata;
            inputs.push_back( input );
        }
        return Evaluate( inputs );
    }
}
