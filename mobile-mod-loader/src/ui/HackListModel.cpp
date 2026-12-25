#include "HackListModel.h"

#include "../Localization.h"
#include "ModHackIds.h"
#include "util/PathUtils.h"

#include <algorithm>
#include <initializer_list>
#include <map>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            std::string ModDisplayName( const ModInfo& info )
            {
                return info.metadata.name.empty() ? info.fileName : info.metadata.name;
            }

            int StatusRank( CapabilityStatus status, bool active )
            {
                switch( status )
                {
                case CapabilityStatus::Supported:
                    return active ? 0 : 1;
                case CapabilityStatus::Partial:
                    return 2;
                case CapabilityStatus::Unsupported:
                    return 3;
                case CapabilityStatus::NotApplicable:
                default:
                    return 4;
                }
            }

            bool CompareRows( const HackRow& a, const HackRow& b )
            {
                if( a.builtin != b.builtin )
                {
                    return a.builtin;
                }
                if( a.builtin )
                {
                    if( a.displayOrder != b.displayOrder )
                    {
                        return a.displayOrder < b.displayOrder;
                    }
                    return a.id < b.id;
                }
                const int rankA = StatusRank( a.status, a.active );
                const int rankB = StatusRank( b.status, b.active );
                if( rankA != rankB )
                {
                    return rankA < rankB;
                }
                const std::string titleA = a.title;
                const std::string titleB = b.title;
                if( titleA != titleB )
                {
                    return titleA < titleB;
                }
                return a.id < b.id;
            }

            bool ContainsPartial( const std::string& text )
            {
                std::string lower;
                lower.reserve( text.size() );
                for( std::size_t i = 0; i < text.size(); ++i )
                {
                    char c = text[ i ];
                    if( c >= 'A' && c <= 'Z' )
                    {
                        c = static_cast< char >( c - 'A' + 'a' );
                    }
                    lower += c;
                }
                return lower.find( "parcial" ) != std::string::npos;
            }

            std::string StripPartialClauses( const std::string& text )
            {
                std::string result = text;
                while( ContainsPartial( result ) )
                {
                    std::string lower;
                    lower.reserve( result.size() );
                    for( std::size_t i = 0; i < result.size(); ++i )
                    {
                        char c = result[ i ];
                        if( c >= 'A' && c <= 'Z' )
                        {
                            c = static_cast< char >( c - 'A' + 'a' );
                        }
                        lower += c;
                    }
                    const std::size_t pos = lower.find( "parcial" );
                    if( pos == std::string::npos )
                    {
                        break;
                    }

                    std::size_t clauseStart = pos;
                    while( clauseStart > 0 &&
                           result[ clauseStart - 1 ] != ';' &&
                           result[ clauseStart - 1 ] != '.' )
                    {
                        --clauseStart;
                    }
                    const bool hasDelimiter = clauseStart > 0;
                    const char delimiter =
                        hasDelimiter ? result[ clauseStart - 1 ] : '\0';
                    const std::size_t removeStart =
                        hasDelimiter ? clauseStart - 1 : clauseStart;

                    std::size_t clauseEnd = pos;
                    while( clauseEnd < result.size() &&
                           result[ clauseEnd ] != '.' )
                    {
                        ++clauseEnd;
                    }
                    const bool hasPeriod =
                        clauseEnd < result.size() && result[ clauseEnd ] == '.';
                    const std::size_t removeEnd =
                        hasPeriod ? clauseEnd + 1 : result.size();

                    result.erase( removeStart, removeEnd - removeStart );
                    if( hasDelimiter && removeStart < result.size() )
                    {
                        result.insert( removeStart, 1, delimiter );
                    }
                }

                // Trim trailing spaces and keep a final period when the
                // removed clause was the end of the description.
                while( !result.empty() &&
                       ( result[ result.size() - 1 ] == ' ' ||
                         result[ result.size() - 1 ] == ';' ) )
                {
                    result.erase( result.size() - 1 );
                }
                if( !result.empty() && result[ result.size() - 1 ] != '.' )
                {
                    result += '.';
                }
                return result;
            }

            const char* StatusLabel( CapabilityStatus status, bool active )
            {
                switch( status )
                {
                case CapabilityStatus::Supported:
                case CapabilityStatus::Partial:
                    return active ? Localization::FromSpanish( "HABILITADO" )
                                  : Localization::FromSpanish( "DESHABILITADO" );
                case CapabilityStatus::NotApplicable:
                    return Localization::FromSpanish( "NO APLICA" );
                case CapabilityStatus::Unsupported:
                default:
                    return Localization::FromSpanish( "NO DISPONIBLE" );
                }
            }

            bool IsHack( const std::string& canonicalId, const char* hackId )
            {
                return canonicalId ==
                       PathUtils::ToLowerAscii( std::string( hackId ) );
            }

            HackOptionDefinition ToggleOption( const char* key,
                                               const char* title,
                                               bool defaultValue )
            {
                HackOptionDefinition option;
                option.key = key;
                option.title = Localization::FromSpanish( title );
                option.type = HackOptionType::Toggle;
                option.defaultValue = defaultValue ? "true" : "false";
                return option;
            }

            HackOptionDefinition ChoiceOption(
                const char* key, const char* title, const char* defaultValue,
                std::initializer_list< const char* > labels,
                std::initializer_list< const char* > values )
            {
                HackOptionDefinition option;
                option.key = key;
                option.title = Localization::FromSpanish( title );
                option.type = HackOptionType::Choice;
                option.defaultValue = defaultValue;
                for( std::initializer_list< const char* >::const_iterator it =
                         labels.begin();
                     it != labels.end(); ++it )
                {
                    option.optionLabels.push_back(
                        Localization::FromSpanish( *it ) );
                }
                option.optionValues.assign( values.begin(), values.end() );
                return option;
            }

            HackOptionDefinition NumberOption(
                const char* key, const char* title, const char* defaultValue,
                float minimumValue, float maximumValue )
            {
                HackOptionDefinition option;
                option.key = key;
                option.title = Localization::FromSpanish( title );
                option.type = HackOptionType::Number;
                option.defaultValue = defaultValue;
                option.minimumValue = minimumValue;
                option.maximumValue = maximumValue;
                return option;
            }
        }

        std::vector< HackOptionDefinition >
        GetHackOptionDefinitions( const std::string& hackId )
        {
            const std::string id = PathUtils::ToLowerAscii( hackId );
            std::vector< HackOptionDefinition > options;

            if( IsHack( id, ModHackIds::OrbitCamera ) )
            {
                options.push_back( ChoiceOption(
                    "RestRotXMode", "Modo de reinicio de giro X", "0",
                    { "Nunca", "Al moverse", "Siempre" },
                    { "0", "1", "2" } ) );
                options.push_back( NumberOption(
                    "SensitivityX", "Sensibilidad X", "0.19",
                    0.01f, 20.0f ) );
                options.push_back( NumberOption(
                    "SensitivityY", "Sensibilidad Y", "0.19",
                    0.01f, 20.0f ) );
                options.push_back( NumberOption(
                    "SensitivityZ", "Sensibilidad Z", "0.5",
                    0.01f, 20.0f ) );
                options.push_back( ToggleOption(
                    "MaintainRotationWhenMoving",
                    "Mantener rotacion al moverse", true ) );
                options.push_back( ToggleOption(
                    "MaintainTargetWhenMoving",
                    "Mantener objetivo al moverse", true ) );
                options.push_back( ToggleOption(
                    "NoInAirWalkerCam", "Sin camara a pie en el aire", true ) );
                options.push_back( ToggleOption(
                    "ZoomEasing", "Suavizar zoom", true ) );
                options.push_back( ToggleOption(
                    "AllowObscuredPlayer", "Permitir jugador oculto", true ) );
                options.push_back( ToggleOption(
                    "GamepadY", "Eje Y para gamepad", false ) );
                options.push_back( NumberOption(
                    "GamepadSensitivityY", "Sensibilidad Y gamepad", "2.3",
                    0.1f, 20.0f ) );
                return options;
            }

            if( IsHack( id, ModHackIds::FreeCamera ) )
            {
                options.push_back( ChoiceOption(
                    "MoveSpeed", "Velocidad de movimiento", "1",
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" },
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" } ) );
                options.push_back( ChoiceOption(
                    "RotateSpeed", "Velocidad de giro", "1",
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" },
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" } ) );
                options.push_back( ChoiceOption(
                    "ZoomSpeed", "Velocidad de zoom", "1",
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" },
                    { "0.25", "0.5", "1", "2", "4", "8", "16", "32" } ) );
                options.push_back( ToggleOption(
                    "InvertHorizontalRotationWhenUpsideDown",
                    "Invertir giro horizontal boca abajo", true ) );
                options.push_back( ToggleOption(
                    "RotationRespectsRoll", "Giro respeta balanceo", true ) );
                return options;
            }

            if( IsHack( id, ModHackIds::DrunkCamera ) )
            {
                options.push_back( ChoiceOption(
                    "MinDegrees", "Angulo minimo", "-10",
                    { "-180", "-90", "-45", "-30", "-20", "-15", "-10", "-5" },
                    { "-180", "-90", "-45", "-30", "-20", "-15", "-10", "-5" } ) );
                options.push_back( ChoiceOption(
                    "MaxDegrees", "Angulo maximo", "10",
                    { "0", "5", "10", "15", "20", "30", "45", "90", "180" },
                    { "0", "5", "10", "15", "20", "30", "45", "90", "180" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::FrameLimiter ) )
            {
                options.push_back( ChoiceOption(
                    "TargetFrameRate", "FPS objetivo", "60",
                    { "15", "24", "30", "48", "60", "72", "90", "120",
                      "144", "165", "240" },
                    { "15", "24", "30", "48", "60", "72", "90", "120",
                      "144", "165", "240" } ) );
                options.push_back( ToggleOption(
                    "LimitWhileOnLoadingScreens",
                    "Limitar en pantallas de carga", false ) );
                options.push_back( ToggleOption(
                    "LimitWhileOnMenus", "Limitar en menus", true ) );
                options.push_back( ChoiceOption(
                    "Method", "Metodo", "0",
                    { "Waitable Timer", "Sleep", "Busy Wait",
                      "Sleep + Busy Wait" },
                    { "0", "1", "2", "3" } ) );
                options.push_back( ChoiceOption(
                    "CompensationLimit", "Limite de compensacion (ms)", "30",
                    { "0", "5", "10", "15", "30", "60", "100" },
                    { "0", "5", "10", "15", "30", "60", "100" } ) );
                options.push_back( ToggleOption(
                    "HighResolutionTimer", "Temporizador de alta resolucion",
                    true ) );
                options.push_back( ToggleOption(
                    "LoadFilesWhileWaiting", "Cargar archivos mientras espera",
                    false ) );
                return options;
            }

            if( IsHack( id, ModHackIds::FrameRateCounter ) )
            {
                options.push_back( ChoiceOption(
                    "Method", "Metodo", "2",
                    { "Cuenta por segundo", "Intervalo promedio", "Tiempo RMS" },
                    { "0", "1", "2" } ) );
                options.push_back( ChoiceOption(
                    "UpdateInterval", "Intervalo de actualizacion", "0.5",
                    { "0", "0.1", "0.25", "0.5", "1", "2", "5" },
                    { "0", "0.1", "0.25", "0.5", "1", "2", "5" } ) );
                options.push_back( ChoiceOption(
                    "DecimalPlaces", "Decimales", "1",
                    { "0", "1", "2" },
                    { "0", "1", "2" } ) );
                options.push_back( ChoiceOption(
                    "Position", "Posicion", "0",
                    { "Arriba izquierda", "Arriba derecha",
                      "Abajo izquierda", "Abajo derecha" },
                    { "0", "1", "2", "3" } ) );
                options.push_back( ChoiceOption(
                    "BackgroundStyle", "Fondo", "1",
                    { "Ninguno", "Sombra", "Rectangulo" },
                    { "0", "1", "2" } ) );
                options.push_back( ChoiceOption(
                    "ForegroundColour", "Color de texto", "white",
                    { "Blanco", "Negro", "Amarillo", "Cian", "Verde", "Rojo" },
                    { "white", "black", "#FFFFFF00", "#FF00FFFF",
                      "#FF00FF00", "#FFFF0000" } ) );
                options.push_back( ChoiceOption(
                    "BackgroundColour", "Color de fondo", "black",
                    { "Negro", "Blanco", "Gris", "Azul" },
                    { "black", "white", "#FF404040", "#FF000080" } ) );
                options.push_back( ChoiceOption(
                    "BackgroundAlpha", "Opacidad de fondo", "0.5",
                    { "0", "0.25", "0.5", "0.75", "1" },
                    { "0", "0.25", "0.5", "0.75", "1" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::AspectRatioSupport ) )
            {
                options.push_back( ToggleOption(
                    "AutomaticAspectRatio",
                    "Proporcion automatica", true ) );
                options.push_back( ChoiceOption(
                    "AspectRatio", "Proporcion de aspecto", "16:9",
                    { "5:4", "4:3", "3:2", "16:10", "16:9", "20:9", "21:9" },
                    { "5:4", "4:3", "3:2", "16:10", "16:9", "20:9", "21:9" } ) );
                options.push_back( ChoiceOption(
                    "HUDMapPosition", "Posicion del radar", "1",
                    { "Arriba izquierda", "Arriba derecha",
                      "Abajo izquierda", "Abajo derecha" },
                    { "0", "1", "2", "3" } ) );
                options.push_back( ToggleOption(
                    "World", "Mundo", true ) );
                options.push_back( ChoiceOption(
                    "FOVMode", "Modo de FOV", "4",
                    { "Bloquear horizontal", "Bloquear vertical",
                      "Ajustar", "Zoom", "Promedio" },
                    { "0", "1", "2", "3", "4" } ) );
                options.push_back( NumberOption(
                    "FOV", "FOV", "78", 1.0f, 179.0f ) );
                options.push_back( ToggleOption(
                    "BonusGame", "Bonus Game", true ) );
                options.push_back( ToggleOption(
                    "HUD", "HUD", true ) );
                options.push_back( ToggleOption(
                    "Menus", "Menus", true ) );
                options.push_back( ToggleOption(
                    "Cursor", "Cursor", true ) );
                options.push_back( ToggleOption(
                    "Movies", "Peliculas", true ) );
                options.push_back( ChoiceOption(
                    "MovieLetterboxColour",
                    "Color de bandas de pelicula", "0xFF000000",
                    { "Negro", "Blanco", "Rojo", "Verde", "Azul",
                      "Amarillo" },
                    { "0xFF000000", "#FFFFFFFF", "#FFFF0000",
                      "#FF00FF00", "#FF0000FF", "#FFFFFF00" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::Letterbox ) )
            {
                options.push_back( ChoiceOption(
                    "AspectRatio", "Proporcion de aspecto", "4:3",
                    { "5:4", "4:3", "3:2", "16:10", "16:9", "20:9", "21:9" },
                    { "5:4", "4:3", "3:2", "16:10", "16:9", "20:9", "21:9" } ) );
                options.push_back( ChoiceOption(
                    "Colour", "Color de las bandas", "0xFF000000",
                    { "Negro", "Blanco", "Rojo", "Verde", "Azul",
                      "Amarillo" },
                    { "0xFF000000", "#FFFFFFFF", "#FFFF0000",
                      "#FF00FF00", "#FF0000FF", "#FFFFFF00" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::SkippableStartCameras ) )
            {
                options.push_back( ToggleOption(
                    "MissionStartCameras",
                    "Camaras de inicio de mision", true ) );
                options.push_back( ToggleOption(
                    "StreetRaceCameras",
                    "Camaras de carrera callejera", false ) );
                options.push_back( ToggleOption(
                    "BonusGameCamera", "Camara de bonus game", false ) );
                return options;
            }

            if( IsHack( id, ModHackIds::SkipMainMenu ) )
            {
                options.push_back( ToggleOption(
                    "SuperSprint", "Iniciar Super Sprint", false ) );
                options.push_back( ChoiceOption(
                    "Level", "Nivel", "1",
                    { "Nivel 1", "Nivel 2", "Nivel 3", "Nivel 4", "Nivel 5",
                      "Nivel 6", "Nivel 7" },
                    { "1", "2", "3", "4", "5", "6", "7" } ) );
                options.push_back( ChoiceOption(
                    "Mission", "Mision", "0",
                    { "Mision 1", "Mision 2", "Mision 3", "Mision 4",
                      "Mision 5", "Mision 6", "Mision 7", "Mision 8",
                      "Mision 9", "Mision 10" },
                    { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::Antialiasing ) )
            {
                options.push_back( ChoiceOption(
                    "MSAA", "Muestras MSAA", "2",
                    { "2x", "4x", "8x", "16x" },
                    { "2", "4", "8", "16" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::StartingCoins ) )
            {
                options.push_back( ChoiceOption(
                    "StartingCoins", "Monedas iniciales", "1000",
                    { "0", "500", "1000", "2500", "5000", "10000", "100000" },
                    { "0", "500", "1000", "2500", "5000", "10000",
                      "100000" } ) );
                return options;
            }

            if( IsHack( id, ModHackIds::NoTimeLimits ) )
            {
                options.push_back( ToggleOption(
                    "MissionCountdownTimer",
                    "Congelar temporizador de mision", true ) );
                options.push_back( ToggleOption(
                    "TimerObjectives",
                    "Congelar objetivos de tiempo", false ) );
                return options;
            }

            if( IsHack( id, ModHackIds::FlippableCars ) )
            {
                options.push_back( ToggleOption(
                    "AICars", "Permitir voltear coches de IA", false ) );
                return options;
            }

            if( IsHack( id, ModHackIds::OneTapPlayerCarDeath ) )
            {
                options.push_back( ToggleOption(
                    "CarsPlayer", "Coches del jugador", true ) );
                options.push_back( ToggleOption(
                    "CarsAIChase", "Coches IA en persecucion", true ) );
                options.push_back( ToggleOption(
                    "CarsAIWaypointRace", "Coches IA en carrera", true ) );
                options.push_back( ToggleOption(
                    "CarsAIWaypointEvade", "Coches IA evasivos", false ) );
                options.push_back( ToggleOption(
                    "CarsAIWaypointTarget", "Coches IA objetivo", false ) );
                options.push_back( ToggleOption(
                    "CarsFree", "Coches libres/trafico", true ) );
                options.push_back( ToggleOption(
                    "Fences", "Vallas", true ) );
                options.push_back( ToggleOption(
                    "StaticPhys", "Fisica estatica", false ) );
                options.push_back( ToggleOption(
                    "DynaPhys", "Fisica dinamica", false ) );
                options.push_back( ToggleOption(
                    "NonPlayerCharacters",
                    "Personajes no jugadores", true ) );
                options.push_back( ToggleOption(
                    "PlayerCharacters",
                    "Otros personajes jugadores", false ) );
                options.push_back( ToggleOption(
                    "Intersects", "Suelo/intersectores", false ) );
                return options;
            }

            return options;
        }

        bool HackHasOptions( const std::string& hackId )
        {
            return !GetHackOptionDefinitions( hackId ).empty();
        }

        HackListModel::HackListModel()
        {
        }

        void HackListModel::SetSource( const ModManager& mods )
        {
            SetSource( HackRegistry::GetInstance(), mods.GetMods(),
                       mods.GetSettings() );
        }

        void HackListModel::SetSource( const HackRegistry& registry,
                                       const std::vector< ModInfo >& mods,
                                       const ModSettings* settings )
        {
            m_Rows.clear();
            const std::vector< HackRegistry::Entry > entries = registry.GetEntries();

            // Which enabled mods require each canonical hack (including the
            // transitive requirements of their RequiredHack declarations).
            std::map< std::string, std::vector< std::string > > enabledBy;
            for( std::size_t m = 0; m < mods.size(); ++m )
            {
                if( !mods[ m ].valid || !mods[ m ].enabled )
                {
                    continue;
                }
                const HackResolution resolution =
                    registry.Resolve( mods[ m ].capabilities.requiredHacks );
                for( std::size_t r = 0; r < resolution.requirements.size(); ++r )
                {
                    const std::string id = resolution.requirements[ r ].id;
                    std::vector< std::string >& names = enabledBy[ id ];
                    const std::string name = ModDisplayName( mods[ m ] );
                    if( std::find( names.begin(), names.end(), name ) == names.end() )
                    {
                        names.push_back( name );
                    }
                }
                const HackResolution optionalResolution =
                    registry.Resolve( mods[ m ].capabilities.optionalHacks );
                for( std::size_t r = 0;
                     r < optionalResolution.requirements.size(); ++r )
                {
                    const std::string id =
                        optionalResolution.requirements[ r ].id;
                    std::vector< std::string >& names = enabledBy[ id ];
                    const std::string name = ModDisplayName( mods[ m ] );
                    if( std::find( names.begin(), names.end(), name ) == names.end() )
                    {
                        names.push_back( name );
                    }
                }
            }

            for( std::size_t i = 0; i < entries.size(); ++i )
            {
                const HackRegistry::Entry& entry = entries[ i ];
                const std::string canonicalId = registry.Canonical( entry.id );
                if( !entry.builtin ||
                    !entry.visibleInHacksTab )
                {
                    continue;
                }
                HackRow row;
                row.id = canonicalId;
                row.displayOrder = entry.displayOrder;
                row.title = entry.title.empty() ? row.id : entry.title;
                if( !entry.description.empty() )
                {
                    const std::string description =
                        StripPartialClauses( entry.description );
                    row.description =
                        Localization::FromSpanish( description.c_str() );
                }
                else if( !entry.reason.empty() )
                {
                    const std::string description =
                        StripPartialClauses( entry.reason );
                    row.description =
                        Localization::FromSpanish( description.c_str() );
                }
                else
                {
                    row.description = Localization::FromSpanish(
                        "Sin descripcion disponible." );
                }
                row.status = entry.status;
                row.category = entry.category;
                row.builtin = entry.builtin;
                row.canToggle = entry.builtin &&
                    entry.status != CapabilityStatus::Unsupported &&
                    entry.status != CapabilityStatus::NotApplicable;
                row.hasOptions =
                    entry.status != CapabilityStatus::Unsupported &&
                    entry.status != CapabilityStatus::NotApplicable &&
                    HackHasOptions( row.id );

                if( entry.builtin )
                {
                    const std::map< std::string, std::vector< std::string > >::const_iterator
                        found = enabledBy.find( row.id );
                    const bool requested =
                        found != enabledBy.end() && !found->second.empty();
                    const bool defaultValue =
                        entry.enabledByDefault || requested;
                    const bool enabled = settings != NULL
                        ? settings->IsHackEnabled( row.id, defaultValue )
                        : false;
                    row.active = enabled;
                    row.switchOn = enabled && row.canToggle;
                    row.statusLabel = StatusLabel( entry.status, row.active );
                    if( enabled && requested )
                    {
                        row.activatedBy =
                            Localization::FromSpanish( "Activado por: " );
                        for( std::size_t n = 0; n < found->second.size(); ++n )
                        {
                            if( n > 0 )
                            {
                                row.activatedBy += ", ";
                            }
                            row.activatedBy += found->second[ n ];
                        }
                    }
                }
                else
                {
                    const std::map< std::string, std::vector< std::string > >::const_iterator
                        found = enabledBy.find( row.id );
                    if( found != enabledBy.end() && !found->second.empty() )
                    {
                        row.active = true;
                        row.activatedBy =
                            Localization::FromSpanish( "Activado por: " );
                        for( std::size_t n = 0; n < found->second.size(); ++n )
                        {
                            if( n > 0 )
                            {
                                row.activatedBy += ", ";
                            }
                            row.activatedBy += found->second[ n ];
                        }
                    }
                    row.statusLabel = StatusLabel( entry.status, row.active );
                    row.switchOn = entry.status == CapabilityStatus::Supported && row.active;
                }
                m_Rows.push_back( row );
            }

            std::sort( m_Rows.begin(), m_Rows.end(), CompareRows );
        }

        const std::vector< HackRow >& HackListModel::GetRows() const
        {
            return m_Rows;
        }

        unsigned int HackListModel::GetCount() const
        {
            return static_cast< unsigned int >( m_Rows.size() );
        }

        unsigned int HackListModel::GetActiveCount() const
        {
            unsigned int count = 0;
            for( std::size_t i = 0; i < m_Rows.size(); ++i )
            {
                if( m_Rows[ i ].active )
                {
                    ++count;
                }
            }
            return count;
        }

        unsigned int HackListModel::GetUnavailableCount() const
        {
            unsigned int count = 0;
            for( std::size_t i = 0; i < m_Rows.size(); ++i )
            {
                if( m_Rows[ i ].status == CapabilityStatus::Unsupported ||
                    m_Rows[ i ].status == CapabilityStatus::NotApplicable )
                {
                    ++count;
                }
            }
            return count;
        }
    }
}
