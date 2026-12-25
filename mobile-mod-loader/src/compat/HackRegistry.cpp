#include "HackRegistry.h"

#include "ModHackIds.h"
#include "util/PathUtils.h"

#include <utility>

namespace MobileModLoader
{
    namespace
    {
        void AddEntry( HackRegistry& registry, const char* id, CapabilityStatus status,
                       const char* title, const char* reason )
        {
            HackRegistry::Entry entry;
            entry.id = id;
            entry.status = status;
            if( title != NULL )
            {
                entry.title = title;
            }
            if( reason != NULL )
            {
                entry.reason = reason;
                entry.description = reason;
            }
            registry.Add( entry );
        }

        void AddBuiltinEntry( HackRegistry& registry, const char* id,
                              const char* category, const char* title,
                              const char* reason, const char* description,
                              CapabilityStatus status,
                              bool enabledByDefault )
        {
            HackRegistry::Entry entry;
            entry.id = id;
            entry.category = category;
            entry.title = title;
            entry.reason = reason;
            entry.description = description != NULL ? description : reason;
            entry.status = status;
            entry.builtin = true;
            entry.enabledByDefault = enabledByDefault;
            registry.Add( entry );
        }

        void AddBuiltinWithDescription(
            HackRegistry& registry, const char* id, const char* category,
            const char* title, const char* reason, const char* description,
            CapabilityStatus status = CapabilityStatus::Partial,
            bool enabledByDefault = false )
        {
            AddBuiltinEntry( registry, id, category, title, reason,
                             description, status, enabledByDefault );
        }

        // The dependency graph declared by the launcher metadata
        // (RequiredHack entries only: hard dependencies).
        struct Dependency
        {
            const char* id;
            const char* requiredHack;
        };

        const Dependency kDependencies[] =
        {
            { "customfiles", "luasupport" },
            { "customfiles", "custommodsavedata" },
            { "custommodsavedata", "customsavedata" },
            { "customrewardquestsupport", "customsavedata" },
            { "customroadbehaviour", "roadnames" },
            { "debugchecks", "debughashes" },
            { "debugchecks", "roadnames" },
            { "debugcommunication", "interprocesscommunication" },
            { "debugtest", "debughashes" },
            { "debugtest", "custommainmenuitems" },
            { "debugtext", "debughashes" },
            { "debugtext", "roadnames" },
            { "developerkeys", "debughashes" },
            { "flacsupport", "customaudioformatsupport" },
            { "filesystemrcfs", "customfiles" },
            { "freecamera", "analoguemouseinput" },
            { "freecamera", "debughashes" },
            { "freeroam", "noautomaticsavedgameload" },
            { "freeroam", "unlockallmissions" },
            { "freeroam", "unlockalloutfits" },
            { "freeroam", "unlockallvehicles" },
            { "freeroam", "nomissionstartcameras" },
            { "hovercarrefraction", "refractionshadersupport" },
            { "ignoreunsupporteddirectinputdevices", "customcontrollersupport" },
            { "letterbox", "aspectratiosupport" },
            { "multiplayer", "dearimgui" },
            { "multiplayer", "nosavedgames" },
            { "multiplayer", "ambientcarsupport" },
            { "multiplayer", "debughashes" },
            { "multiplayer", "customlimits" },
            { "multiplayer", "custommainmenuitems" },
            { "multiplayer", "noexplosionexitdelay" },
            { "multiplayer", "unlockalloutfits" },
            { "multiplayer", "unlockallvehicles" },
            { "multiplayer", "unlockallmissions" },
            { "nosavedgames", "noautomaticsavedgameload" },
            { "nosavedgames", "custommainmenuitems" },
            { "oggvorbissupport", "customaudioformatsupport" },
            { "orbitcamera", "analoguemouseinput" },
            { "perlevelcoincount", "customsavedata" },
            { "refractionshadersupport", "customvertexshadersupport" },
            { "spheremaps", "customvertexshadersupport" },
            { "trainer", "dearimgui" },
            { "trainer", "debughashes" },
            { "xinput", "customcontrollersupport" }
        };

        // Hacks-tab presentation order. Entries are marked visible from this
        // catalog table instead of a separate list in HackListModel.
        const char* const kVisibleHacks[] =
        {
            ModHackIds::NoCheats,
            ModHackIds::NoJumpLimit,
            ModHackIds::NoTimeLimits,
            ModHackIds::UnlockAllMissions,
            ModHackIds::UnlockAllOutfits,
            ModHackIds::UnlockAllVehicles,
            ModHackIds::UnlockBonusGame,
            ModHackIds::CancellableInitialWalk,
            ModHackIds::NoAudio,
            ModHackIds::OrbitCamera,
            ModHackIds::InvertCameraControls,
            ModHackIds::FreeCamera,
            ModHackIds::DrunkCamera,
            ModHackIds::NoAutomaticSavedGameLoad,
            ModHackIds::NoSavedGames,
            ModHackIds::PerLevelCoinCount,
            ModHackIds::ReplayableBonusMissions,
            ModHackIds::SkipMainMenu,
            ModHackIds::StartingCoins,
            ModHackIds::BugFixes,
            ModHackIds::RestoreWaspDestroyDialog,
            ModHackIds::Antialiasing,
            ModHackIds::HoverCarRefraction,
            ModHackIds::LensFlare,
            ModHackIds::SphereMaps,
            ModHackIds::FrameLimiter,
            ModHackIds::FrameRateCounter,
            ModHackIds::AspectRatioSupport,
            ModHackIds::Letterbox,
            ModHackIds::InteriorJumping,
            ModHackIds::InteriorKicking,
            ModHackIds::InteriorSprinting,
            ModHackIds::NoIntroductionMovies,
            ModHackIds::SkippableFMVs,
            ModHackIds::SkippableStartCameras,
            ModHackIds::FlippableCars,
            ModHackIds::NoExplosionExitDelay,
            ModHackIds::NoFastCarReset,
            ModHackIds::OneTapPlayerCarDeath,
            ModHackIds::NoCoins,
            ModHackIds::NoGags,
            ModHackIds::NoHitAndRunMusic,
            ModHackIds::NoHitAndRun,
            ModHackIds::NoPedestrians,
            ModHackIds::NoSuppressedDrivers,
            ModHackIds::NoTraffic,
            ModHackIds::NoWrenches
        };
    }

    const HackRequirement* HackResolution::Find( const std::string& id ) const
    {
        const std::string key = PathUtils::ToLowerAscii( id );
        for( std::size_t i = 0; i < requirements.size(); ++i )
        {
            if( requirements[ i ].id == key )
            {
                return &requirements[ i ];
            }
        }
        return NULL;
    }

    HackRegistry::HackRegistry()
    {
    }

    const HackRegistry& HackRegistry::GetInstance()
    {
        static const HackRegistry instance = BuildBuiltin();
        return instance;
    }

    HackRegistry HackRegistry::BuildBuiltin()
    {
        HackRegistry registry;

        AddEntry( registry, "customfiles", CapabilityStatus::Supported,
                  "Custom Files",
                  "Montaje de CustomFiles/ y AdditionalFiles/; PathHandlers y "
                  "CustomFiles.lua requieren LuaSupport." );
        AddEntry( registry, ModHackIds::FileSystemRCFs, CapabilityStatus::Partial,
                  "File System RCFs",
                  "Lectura de archivos sueltos y .rcf raiz via BaseGameFiles "
                  "expuesta a ReadFile/Exists/DirectoryGetEntries de Lua; "
                  "DirectoryGetEntries solo enumera directorios sueltos (los "
                  ".rcf guardan hashes sin nombres)." );
        AddEntry( registry, "customtext", CapabilityStatus::Partial,
                  "Custom Text",
                  "Overrides globales, por nivel y por mision implementados." );
        AddEntry( registry, "customheadlights", CapabilityStatus::Partial,
                  "Custom Headlights",
                  "Implementado." );
        AddEntry( registry, "customlimits", CapabilityStatus::Partial,
                  "Custom Limits",
                  "Lee el CustomLimits.ini de todos los mods habilitados y "
                  "combina los limites de capacidad tomando el mayor valor "
                  "pedido (con clamps seguros): DeletedEntityLimit, "
                  "ActionButtonLimit (multiplo de 8), SkidMarkLimit, "
                  "HuskLimit, CarLimit, RoadLimit, IntersectionLimit, "
                  "RoadSegmentLimit, CubeShapeLimit, Region Limit/"
                  "EntityLimit/RoadSegmentLimit, TreeNodes DrawDistance y "
                  "BoundsMinimumY/BoundsMaximumY (en blanco conserva el "
                  "valor del k-d Tree), Billboards QuadGroupLimit/QuadLimit, "
                  "VehicleLimit, CharacterLimit, StaticPhysLimit, "
                  "AnimCollLimit, FenceLimit, DynaPhysLimit, "
                  "[Sound] PlayingClipPlayerLimit/PlayingStreamPlayerLimit, "
                  "ArgumentLengthLimit (buffer de consola), "
                  "[AnimEntities] AnimLimit/AnimCollLimit/StatePropLimit/"
                  "MultiControllerLimit/DArrowAnimLimit/WArrowAnimLimit, "
                  "[Heaps] TempSize/LevelHUDNormalGameSize/"
                  "LevelHUDBonusGameSize (flotantes), [Missions] StageLimit, "
                  "[Pedestrians] GroupLimit/PathLimit y [Triggers] "
                  "VolumeLimit; los arrays/pools afectados se dimensionan "
                  "dinamicamente; valores ausentes conservan los fallbacks "
                  "originales." );
        AddEntry( registry, "customcarsupport", CapabilityStatus::Partial,
                  "Custom Car Support",
                  "Index, husk/no-husk/is-husk, fake wheels, skid marks, "
                  "sparks traseros y NoBumperCam implementados." );
        AddEntry( registry, "custombonusmissionsupport", CapabilityStatus::Partial,
                  "Custom Bonus Mission Support",
                  "Indice de mision de dialogo por personaje de carrera "
                  "implementado." );
        AddEntry( registry, "customroadbehaviour", CapabilityStatus::Partial,
                  "Custom Road Behaviour",
                  "XML leido (DisableTrafficGroundSnapping/UTurnTolerance)." );
        AddEntry( registry, "roadnames", CapabilityStatus::Partial,
                  "Road Names",
                  "Nombres de carretera conservados en release "
                  "(Road::SetName/GetName) y usados por CustomRoadBehaviour "
                  "para aplicar ajustes por nombre." );
        AddEntry( registry, "customdialoguecharactercodes", CapabilityStatus::Partial,
                  "Custom Dialogue Character Codes",
                  "INIs de codigos y trajes no genericos aplicados al dialogo." );
        AddEntry( registry, "customstatstotals", CapabilityStatus::Partial,
                  "Custom Stats Totals",
                  "Totales dinamicos y aviso de secciones del scrapbook "
                  "implementados." );
        AddEntry( registry, "customlicensescreentime", CapabilityStatus::Partial,
                  "Custom License Screen Time",
                  "Time= aplicado; el salto por el usuario esta pendiente." );
        AddEntry( registry, "customtrafficsupport", CapabilityStatus::Partial,
                  "Custom Traffic Support",
                  "DynamicTraffic Type=Slots, AllocatedCars, MaxTraffic y "
                  "MaxTrafficOnFoot aplicados a TrafficManager." );
        AddEntry( registry, "customaudiosupport", CapabilityStatus::Partial,
                  "Custom Audio Support",
                  "MusicSamplingRate (con el loader ya inicializado antes de "
                  "los singletons), MusicEventIndex por interior y "
                  "StartAmbienceEventIndex por nivel/mision aplicados." );
        AddEntry( registry, "custominteriorsupport", CapabilityStatus::Partial,
                  "Custom Interior Support",
                  "Centros, radios, niveles, MirrorXX..WW y "
                  "ResetAmbientCharacter aplicados." );
        AddEntry( registry, "customtriggeractions", CapabilityStatus::Partial,
                  "Custom Trigger Actions",
                  "ChangeTrafficGroup con condicion IsPlayer por locator "
                  "aplicado; otras acciones/condiciones pendientes." );
        AddEntry( registry, ModHackIds::AdditionalScriptFunctionality,
                  CapabilityStatus::Partial,
                  "Additional Script Functionality",
                  "Game.lua de FCM se carga y los handlers *.mfk/*.con emiten "
                  "contenido con Output(); comandos ASF registrados en consola "
                  "(traffic/ped group, DisableTrigger, payout, allow-cancel, "
                  "Hit&Run, sonido de coleccionable, tuning de stage). "
                  "Checkpoints (CHECKPOINT_HERE/SetCheckpoint*/"
                  "IfCurrentCheckpoint) con estado persistente por mision, "
                  "condiciones outsidetrigger y hitandruncaught con trigger/"
                  "delay, y configuracion de vehicle-characters/suppression; "
                  "el modelo 3D adjunto al joint del coche y el resto de "
                  "comandos ASF siguen siendo no-op documentados." );
        AddEntry( registry, ModHackIds::DynamicTreeNodeEntityLimits,
                  CapabilityStatus::Partial,
                  "Dynamic Tree Node Entity Limits",
                  "NodeSwapArray crece dinamicamente bajo RequiredHack (tope "
                  "16384 por nodo)." );
        AddEntry( registry, "hacksupport", CapabilityStatus::Supported,
                  "Hack Support",
                  "Equivalente: Mobile Mod Loader." );
        AddEntry( registry, "luasupport", CapabilityStatus::Partial,
                  "Lua Support",
                  "Runtime Lua 5.3.5 integrado (CustomFiles.lua de inicio, "
                  "PathHandlers y API de mods)." );
        AddEntry( registry, ModHackIds::IncreasedRewardLimits, CapabilityStatus::Partial,
                  "Increased Reward Limits",
                  "Lee IncreasedRewardLimits.ini ([Previews] SkinLimit), "
                  "inventario de tienda dinamico, previews de ropa ampliadas "
                  "y compras extra en memoria; la galeria mantiene 3 slots "
                  "visuales." );
        AddEntry( registry, ModHackIds::CustomCharacterSupport, CapabilityStatus::Partial,
                  "Custom Character Support",
                  "Lee CustomCharacterSupport.ini: BlendModeSupport, IsLisa, "
                  "IsMarge e IdleAnimationWeight." );
        AddEntry( registry, ModHackIds::OverrideShaderParameters, CapabilityStatus::Partial,
                  "Override Shader Parameters",
                  "Lee OverrideShaderParameters.xml y aplica parametros a los "
                  "shaders P3D/GLES2 con comodines." );
        AddEntry( registry, ModHackIds::VideoTextureSupport, CapabilityStatus::Partial,
                  "Video Texture Support",
                  "Texturas .rmv Bink con FFmpeg: clips chicos precargados en "
                  "RAM, streaming con worker y limite de 4 videos, loop "
                  "automatico, PDDI dinamico y fallback al primer frame; exige "
                  "dimensiones potencia de 2." );
        AddEntry( registry, ModHackIds::OggVorbisSupport, CapabilityStatus::Partial,
                  "Ogg Vorbis Support",
                  "Redireccion .rsd -> .ogg y conversion a RSD PCM con "
                  "FFmpeg/OpenAL." );
        AddEntry( registry, "customaudioformatsupport", CapabilityStatus::Partial,
                  "Custom Audio Format Support",
                  "Base de formatos de audio alternativos; Ogg Vorbis "
                  "implementado con FFmpeg, FLAC/FADPCM no implementados." );
        AddEntry( registry, ModHackIds::CustomSaveData, CapabilityStatus::Partial,
                  "Custom Save Data",
                  "Lado a lado <save>.mmldata con enlace debil al guardado y "
                  "copia/recuperacion atomica; PerLevelCoinCount persiste sus "
                  "bancos por nivel." );
        AddEntry( registry, ModHackIds::CustomModSaveData, CapabilityStatus::Partial,
                  "Custom Mod Save Data",
                  "Gestion central de datos por mod sobre CustomSaveData "
                  "(carga/guardado/borrado y API de sesion)." );
        AddEntry( registry, ModHackIds::CustomMainMenuItems, CapabilityStatus::Partial,
                  "Custom Main Menu Items",
                  "Permite a los hacks ocultar o ajustar entradas de menu; "
                  "NoSavedGames oculta Load/Resume y desactiva Save en pausa." );
        AddEntry( registry, ModHackIds::CustomMissionSkipFailCounts,
                  CapabilityStatus::Partial,
                  "Custom Mission Skip Fail Counts",
                  "Lee CustomMissionSkipFailCounts.ini ([Miscellaneous] "
                  "FailCount, FailCountL<n> y FailCountL<n>M<m>); un valor "
                  "negativo desactiva la opcion de saltar mision." );
        AddEntry( registry, ModHackIds::CustomSkinPreviewAnimations,
                  CapabilityStatus::Partial,
                  "Custom Skin Preview Animations",
                  "Lee CustomSkinPreviewAnimations.ini ([Miscellaneous] "
                  "<nivel>=<animacion>) para elegir la animacion de preview "
                  "de ropa por nivel." );
        AddEntry( registry, ModHackIds::CustomShopSupport,
                  CapabilityStatus::Partial,
                  "Custom Shop Support",
                  "Lee <CarShop Level Character Conversation> de "
                  "CustomShopSupport.xml y el alias legacy "
                  "CustomCarShopSupport.ini (Character/Conversation; usar "
                  "Conversation vacio desactiva el dialogo de compra). "
                  "Tambien lee bloques SkinShop/PhoneBooth con Drawable, "
                  "HideLocked, <Selector Level/Locator>, FreeItems, "
                  "IncludedItems/Whitelist (filtra el catalogo base; vacio "
                  "excluye Reward Cars/skins base), "
                  "ExcludedItems/Blacklist, Path y RepairCost; cambia el "
                  "icono del locator y aplica las listas en las pantallas "
                  "de compra de ropa y cabinas de telefono." );
        AddEntry( registry, ModHackIds::PhoneBoothPreviewSupport3D,
                  CapabilityStatus::Partial,
                  "3D Phone Booth Preview Support",
                  "Lee 3DPhoneBoothPreviewSupport.ini y muestra los coches "
                  "con modelos 3D sobre el fondo configurado, con Radius y "
                  "DarkenLockedCars; FullScreen se reconoce pero el layout "
                  "Scrooby fijo no se reescala." );
        AddEntry( registry, ModHackIds::IncreasedVideoResolutionSupport,
                  CapabilityStatus::Partial,
                  "Increased Video Resolution Support",
                  "Eleva los segmentos de video a 2048x1024 con hasta 9 "
                  "teselas (aprox. 6144x3072) en la estrategia de render y "
                  "copia por teselas en el reproductor FFmpeg/Bink." );
        AddEntry( registry, ModHackIds::NoBonusGame,
                  CapabilityStatus::Partial,
                  "No Bonus Game",
                  "Fuerza el minijuego/bonus game como no disponible aunque "
                  "UnlockBonusGame este activo." );
        AddEntry( registry, ModHackIds::CustomRewardQuestSupport,
                  CapabilityStatus::Partial,
                  "Custom Reward Quest Support",
                  "Lee CustomRewardQuestSupport.ini ([ShowQuestComplete]) y "
                  "amplia BindReward con los tipos wasps, busted, doorbell, "
                  "evaded, getin, hitandrun y maxcoins; Wasps usa el contador "
                  "de avispas del CharacterSheet y Busted un contador por "
                  "nivel en CustomSaveData. Otros tipos se aceptan pero su "
                  "desbloqueo sigue sin implementar." );
        AddEntry( registry, ModHackIds::CustomAnimationSetSupport,
                  CapabilityStatus::Partial,
                  "Custom Animation Set Support",
                  "Las tiendas de ropa usan el animation set indicado al "
                  "crear el personaje jugador (AddCharacter/AddPCCharacter) "
                  "en SwapData/PreloadCharacter en vez del conjunto fijo por "
                  "nivel." );
        AddEntry( registry, ModHackIds::WalkerCameraDataSupport,
                  CapabilityStatus::Partial,
                  "Walker Camera Data Support",
                  "Corrige la carga de Walker Camera Data chunks (min/max "
                  "magnitude, elevacion y target offset) cuando el hack esta "
                  "pedido; el chunk art/walkercam.p3d de FTSIY usa el ID por "
                  "defecto del CharacterTarget." );
        AddEntry( registry, ModHackIds::NoMainMenuCameraAnimations,
                  CapabilityStatus::Partial,
                  "No Main Menu Camera Animations",
                  "Desactiva las animaciones 3D del CamAndSet del frontend "
                  "(y evita el assert cuando un camset.p3d personalizado no "
                  "trae multicontroller); pensado para FHAR Demo." );
        AddEntry( registry, ModHackIds::HUDMapIgnorePlayerHeight,
                  CapabilityStatus::Partial,
                  "HUD Map Ignore Player Height",
                  "El calculo de altura del HUD map ya fija player.y y "
                  "mission.y a 0 en CalculateCameraHeight, por lo que ignora "
                  "la altura del jugador." );
        AddEntry( registry, ModHackIds::CustomVertexShaderSupport,
                  CapabilityStatus::Partial,
                  "Custom Vertex Shader Support",
                  "Dependencia de launcher para shaders de vertice "
                  "personalizados; el PDDI GLES2 del port no recompila shaders "
                  "de vertice personalizados (solo soporte parcial de "
                  "compatibilidad)." );
        AddEntry( registry, ModHackIds::RefractionShaderSupport,
                  CapabilityStatus::Partial,
                  "Refraction Shader Support",
                  "Dependencia de HoverCarRefraction; acepta los parametros de "
                  "refraccion de shaders de GeometryVehicle sin crash, pero el "
                  "efecto visual de captura/refraccion no se reproduce en "
                  "GLES2." );
        AddEntry( registry, "direct3d9", CapabilityStatus::NotApplicable,
                  "Direct3D9",
                  "Renderer de Windows; el port usa GLES2. Una capa de "
                  "traduccion D3D9 no esta implementada." );
        {
            HackRegistry::Entry lensflare;
            lensflare.id = ModHackIds::LensFlare;
            lensflare.status = CapabilityStatus::Partial;
            lensflare.title = "Lens Flare";
            lensflare.reason =
                "Mod integrado del launcher (Enabled=1 en su Meta.ini); el "
                "interruptor habilita el dibujo de LensFlareDSG en el puerto "
                "(GLES2) usando el fallback sin occlusion PDDI, porque el "
                "puerto anterior salia por RAD_WIN32.";
            lensflare.description =
                "Activa los efectos de destellos de luz de las lentes.";
            lensflare.category = "Graphics";
            lensflare.builtin = true;
            lensflare.enabledByDefault = true;
            registry.Add( lensflare );
        }

        //------------------------------------------------------------------------
        // Launcher built-in hacks (the Hacks tab categories). These are
        // implemented as engine hooks in code/modhacks and toggled by the
        // user in ModLoader.ini.
        //------------------------------------------------------------------------
        AddBuiltinWithDescription( registry, ModHackIds::NoCheats, "Cheats Mods",
                    "No Cheats",
                    "Bloquea la entrada de codigos de trucos en CheatInputSystem.",
                    "Deshabilita la posibilidad de introducir códigos de trucos." );
        AddBuiltinWithDescription( registry, ModHackIds::NoJumpLimit, "Cheats Mods",
                    "No Jump Limit",
                    "Permite encadenar salto doble sin limite; implementado en JumpAction.",
                    "Permite realizar saltos dobles ilimitados mientras el personaje está en el aire." );
        AddBuiltinWithDescription( registry, ModHackIds::NoTimeLimits, "Cheats Mods",
                    "No Time Limits",
                    "Congela Mission y TimerObjective segun MissionCountdownTimer/TimerObjectives.",
                    "Desactiva la cuenta regresiva." );
        AddBuiltinWithDescription( registry, ModHackIds::UnlockAllMissions, "Cheats Mods",
                    "Unlock All Missions",
                    "Activa CHEAT_ID_UNLOCK_MISSIONS al arrancar.",
                    "Desbloquea todos los niveles y misiones." );
        AddBuiltinWithDescription( registry, ModHackIds::UnlockAllOutfits, "Cheats Mods",
                    "Unlock All Outfits",
                    "Activa CHEAT_ID_UNLOCK_SKINS al arrancar (sin exigir 100% completado).",
                    "Desbloquea todos los atuendos." );
        AddBuiltinWithDescription( registry, ModHackIds::UnlockAllVehicles, "Cheats Mods",
                    "Unlock All Vehicles",
                    "Activa CHEAT_ID_UNLOCK_VEHICLES al arrancar (sin exigir 100% completado).",
                    "Desbloquea todos los vehículos del juego." );
        AddBuiltinWithDescription( registry, ModHackIds::UnlockBonusGame, "Cheats Mods",
                    "Unlock Bonus Game",
                    "Desbloquea el minijuego/bonus game desde el menu.",
                    "Desbloquea todos los mapas del modo de bonificación." );

        AddBuiltinWithDescription( registry, ModHackIds::CancellableInitialWalk, "Gameplay",
                    "Cancellable Initial Walk",
                    "Permite cancelar la caminata inicial con los controles del jugador.",
                    "Permite cancelar el desplazamiento automático del personaje al inicio de una misión utilizando los controles de movimiento." );
        AddBuiltinWithDescription( registry, ModHackIds::NoAudio, "Gameplay",
                    "No Audio",
                    "Aplica MUTE antes de crear SoundManager.",
                    "Hace que el juego funcione sin audio." );
        AddBuiltinWithDescription( registry, ModHackIds::OrbitCamera, "Gameplay",
                    "On Foot Orbit Camera",
                    "Camara orbital a pie con arrastre/pellizco tactil y right stick; reemplaza WalkerCam solo con el hack activo.",
                    "Permite controlar la cámara orbital a pie con gestos táctiles o el stick derecho." );
        AddBuiltinWithDescription( registry, ModHackIds::InvertCameraControls, "Gameplay",
                    "Invert Camera Controls",
                    "Fuerza el modo invertido de controles de camara usando el "
                    "mismo flag de runtime que InvertCamControl (pausa); al "
                    "desactivarlo se conserva el ajuste original.",
                    "Invierte la dirección de los controles de la cámara." );
        AddBuiltinWithDescription( registry, ModHackIds::FreeCamera, "Gameplay",
                    "Free Camera",
                    "Camara libre con joystick/arrastre/right stick y botones "
                    "tactiles FREE/NOCLIP; opciones MoveSpeed, RotateSpeed y "
                    "ZoomSpeed en [HackOptions].",
                    "Activa una cámara libre controlable con gestos táctiles o el stick derecho, con botones FREE y NOCLIP." );
        AddBuiltinWithDescription( registry, ModHackIds::DrunkCamera, "Gameplay",
                    "Drunk Camera",
                    "Balanceo suave de roll entre MinDegrees y MaxDegrees en "
                    "[HackOptions] Option.DrunkCamera.",
                    "Añade un balanceo suave a la cámara, configurable entre un ángulo mínimo y máximo." );
        AddBuiltinWithDescription( registry, ModHackIds::NoAutomaticSavedGameLoad, "Gameplay",
                    "No Automatic Saved Game Load",
                    "Evita el autoload del ultimo guardado tras comprobar la memoria.",
                    "Evita que el juego cargue automáticamente la partida guardada más reciente." );
        AddBuiltinWithDescription( registry, ModHackIds::NoSavedGames, "Gameplay",
                    "No Saved Games",
                    "Bloquea guardar/cargar y, con CustomMainMenuItems, oculta "
                    "Load/Resume en el menu principal y desactiva Save en "
                    "pausa.",
                    "Desactiva la posibilidad de guardar y cargar partidas." );
        AddBuiltinWithDescription( registry, ModHackIds::PerLevelCoinCount, "Gameplay",
                    "Per Level Coin Count",
                    "Contador por nivel con persistencia en el sidecar "
                    "CustomSaveData (<save>.mmldata).",
                    "Permite que cada nivel tenga su propio contador de monedas." );
        AddBuiltinWithDescription( registry, ModHackIds::ReplayableBonusMissions, "Gameplay",
                    "Replayable Bonus Missions",
                    "Permite repetir misiones bonus completadas (bm1/iconos).",
                    "Permite volver a jugar las misiones de bonificación que ya hayas completado." );
        AddBuiltinWithDescription( registry, ModHackIds::SkipMainMenu, "Gameplay",
                    "Skip Main Menu",
                    "Salta el menu principal al nivel/mision o Super Sprint configurados.",
                    "Permite omitir el menú principal e iniciar directamente un nivel, una misión específica o un mapa del modo de bonificación." );
        AddBuiltinWithDescription( registry, ModHackIds::StartingCoins, "Gameplay",
                    "Starting Coins",
                    "Aplica StartingCoins al iniciar partida nueva.",
                    "Permite establecer la cantidad de monedas con las que comenzarás una partida nueva." );

        // Built-in mods that the launcher shows enabled by default (BugFixes
        // metadata has Enabled=1) or as optional mod feature hacks. They are
        // selectable here under the requested "Bugs Fixes" category.
        AddBuiltinWithDescription( registry, ModHackIds::BugFixes, "Bugs Fixes",
                    "Bug Fixes",
                    "Corrige el cursor con aspect ratio distinto de 1:1, las "
                    "animaciones de steering/sway, el crash al introducir "
                    "trucos en el menu principal y la rotacion de sombras e "
                    "iconos de radar sobre objetos moviles, entre otros; "
                    "activado por defecto.",
                    "Corrige varios errores del juego, como el cursor con proporciones incorrectas, las animaciones de dirección y giro, el crash al introducir trucos en el menú principal y la rotación de sombras e iconos del radar en objetos móviles.",
                    CapabilityStatus::Partial, true );
        AddBuiltinWithDescription( registry, ModHackIds::RestoreWaspDestroyDialog, "Bugs Fixes",
                    "Restore Wasp Destroy Dialog",
                    "Restaura el dialogo al destruir camaras avispa como se "
                    "pretendia originalmente; opcion DisableObjectDestroyDialog "
                    "en RestoreWaspDestroyDialog.ini; activado si un mod lo "
                    "pide (OptionalHack/RequiredHack) o desde esta pestana.",
                    "Restaura el diálogo que aparece al destruir cámaras avispa." );
        AddBuiltinWithDescription( registry, ModHackIds::Antialiasing, "Graphics",
                    "Antialiasing",
                    "Solicita MSAA al contexto SDL/EGL segun MSAA; depende del soporte de la GPU.",
                    "Permite activar y seleccionar cualquier nivel de antialiasing compatible con la gpu." );
        AddBuiltinWithDescription( registry, ModHackIds::HoverCarRefraction, "Graphics",
                    "Hover Car Refraction",
                    "Activo por defecto como mod integrado; acepta la cadena "
                    "RefractionShaderSupport/CustomVertexShaderSupport y los "
                    "parametros de shader de GeometryVehicle sin crash; el "
                    "efecto visual de refraccion de consola no se reproduce "
                    "en GLES2.",
                    "Restaura el efecto de refracción del aerodeslizador del Profesor Frink, reproduciendo el efecto presente en las versiones de consola del juego.",
                    CapabilityStatus::Partial, true );
        AddBuiltinWithDescription( registry, ModHackIds::SphereMaps, "Graphics",
                    "Sphere Map Reflections",
                    "Requiere CustomVertexShaderSupport (shader GLES2 no reconstruido). No disponible.",
                    "Mejora los reflejos de los vehículos al implementar nuevamente los mapas esféricos utilizados en las versiones de consola del juego. Esta implementación está basada en la versión de Xbox.",
                    CapabilityStatus::Unsupported );
        AddBuiltinWithDescription( registry, ModHackIds::FrameLimiter, "Graphics",
                    "Frame Limiter",
                    "Limita los FPS a TargetFrameRate con opciones "
                    "LimitWhileOnLoadingScreens/LimitWhileOnMenus, Method, "
                    "CompensationLimit, HighResolutionTimer y "
                    "LoadFilesWhileWaiting; activado por defecto.",
                    "Limita los FPS del juego a una frecuencia configurable.",
                    CapabilityStatus::Partial, true );
        AddBuiltinWithDescription( registry, ModHackIds::FrameRateCounter, "Graphics",
                    "Frame Rate Counter",
                    "Contador de FPS superpuesto con Method, UpdateInterval, "
                    "DecimalPlaces, Position, BackgroundStyle y colores.",
                    "Muestra un contador de FPS en pantalla." );
        AddBuiltinWithDescription( registry, ModHackIds::AspectRatioSupport, "Graphics",
                    "Aspect Ratio Support",
                    "Adapta el campo de vision, el HUD, los menus, el cursor y "
                    "las peliculas a diferentes proporciones de pantalla; "
                    "activado por un mod que lo pide o desde esta pestana.",
                    "Permite que el juego se adapte a diferentes proporciones de pantalla." );
        AddBuiltinWithDescription( registry, ModHackIds::Letterbox, "Graphics",
                    "Letterbox",
                    "Aplica bandas para ajustar la imagen a una proporcion "
                    "concreta; requiere Aspect Ratio Support y se activa por "
                    "un mod o desde esta pestana.",
                    "Permite aplicar bandas laterales o superiores para mostrar el juego en una proporcion de aspecto concreta." );

        AddBuiltinWithDescription( registry, ModHackIds::InteriorJumping, "Interior Mods",
                    "Interior Jumping",
                    "Permite saltar dentro de interiores al quitar el bloqueo de estado.",
                    "Permite saltar mientras te encuentras dentro de los edificios." );
        AddBuiltinWithDescription( registry, ModHackIds::InteriorKicking, "Interior Mods",
                    "Interior Kicking",
                    "Permite golpear dentro de interiores al quitar el bloqueo de Character::Kick.",
                    "Permite patear a los personajes mientras te encuentras dentro de los edificios." );
        AddBuiltinWithDescription( registry, ModHackIds::InteriorSprinting, "Interior Mods",
                    "Interior Sprinting",
                    "Permite sprint (Dash/Turbo) dentro de interiores.",
                    "Permite correr mientras te encuentras dentro de los edificios." );

        AddBuiltinWithDescription( registry, ModHackIds::NoIntroductionMovies, "Movies",
                    "No Introduction Movies",
                    "Aplica SKIPMOVIE antes del arranque.",
                    "Desactiva los videos que aparecen después de la pantalla de licencia y al comenzar una partida nueva." );
        AddBuiltinWithDescription( registry, ModHackIds::SkippableFMVs, "Movies",
                    "Skippable FMVs",
                    "Permite saltar la intro y FMVs de mision aunque no se hayan visto.",
                    "Permite omitir el video de introducción del juego, así como los videos de las misiones que todavía no hayas visto." );
        AddBuiltinWithDescription( registry, ModHackIds::SkippableStartCameras, "Movies",
                    "Skippable Start Cameras",
                    "Permite saltar camaras de inicio de mision, carrera "
                    "callejera o bonus game segun MissionStartCameras, "
                    "StreetRaceCameras y BonusGameCamera en [HackOptions].",
                    "Permite omitir las cámaras de inicio de misión, de carreras callejeras y del modo de bonificación." );

        AddBuiltinWithDescription( registry, ModHackIds::FlippableCars, "Vehicles",
                    "Flippable Cars",
                    "Desactiva el estabilizador aereo (DurangoStyleStabilizer); opcion AICars.",
                    "Permite que los vehículos puedan dar vueltas en el aire." );
        AddBuiltinWithDescription( registry, ModHackIds::NoExplosionExitDelay, "Vehicles",
                    "No Explosion Exit Delay",
                    "Elimina el retardo de 3 s antes de la explosion/escape.",
                    "Elimina los 3 segundos de espera antes de que el personaje salga automáticamente de su vehículo cuando está a punto de explotar." );
        AddBuiltinWithDescription( registry, ModHackIds::NoFastCarReset, "Vehicles",
                    "No Fast Car Reset",
                    "Evita el reset automatico por velocidad >720 km/h.",
                    "Evita que el juego reinicie los vehículos que superen los 720 km/h." );
        AddBuiltinWithDescription( registry, ModHackIds::OneTapPlayerCarDeath, "Vehicles",
                    "One Tap Player Car Death",
                    "Destruye el coche del jugador de un golpe segun las opciones de tipos de objeto.",
                    "Hace que el vehículo del jugador sea destruido al recibir un solo impacto de determinados tipos de objetos configurables." );

        AddBuiltinWithDescription( registry, ModHackIds::NoCoins, "World",
                    "No Coins",
                    "Bloquea spawn de monedas sin hacer gratuitas las recompensas.",
                    "Desactiva la aparición de monedas en el mundo, pero no hace que las recompensas sean gratuitas." );
        AddBuiltinWithDescription( registry, ModHackIds::NoGags, "World",
                    "No Gags",
                    "Desactiva gags de interior/AnimSwitch.",
                    "Desactiva las bromas y situaciones cómicas interactivas del mundo." );
        AddBuiltinWithDescription( registry, ModHackIds::NoHitAndRunMusic, "World",
                    "No Hit & Run Music",
                    "Omite la musica especial de Hit & Run en MusicPlayer.",
                    "Desactiva la música especial que suena durante una persecución de Hit & Run." );
        AddBuiltinWithDescription( registry, ModHackIds::NoHitAndRun, "World",
                    "No Hit & Run",
                    "Desactiva HitnRunManager (sin persecucion ni musica).",
                    "Desactiva la posibilidad de que se produzcan persecuciones de Hit & Run." );
        AddBuiltinWithDescription( registry, ModHackIds::NoPedestrians, "World",
                    "No Pedestrians",
                    "Aplica NOPEDS / AllowAddingPeds(false).",
                    "Desactiva la aparición de peatones en el mundo." );
        AddBuiltinWithDescription( registry, ModHackIds::NoSuppressedDrivers, "World",
                    "No Suppressed Drivers",
                    "Ignora la lista de drivers suprimidos en VehicleCentral.",
                    "Desactiva los conductores suprimidos del juego." );
        AddBuiltinWithDescription( registry, ModHackIds::NoTraffic, "World",
                    "No Traffic",
                    "Aplica NOTRAFFIC / disable traffic.",
                    "Desactiva la aparición de tráfico en el mundo." );
        AddBuiltinWithDescription( registry, ModHackIds::NoWrenches, "World",
                    "No Wrenches",
                    "Desactiva creacion y recogida de WrenchIcon.",
                    "Desactiva la aparición de llaves inglesas en el mundo." );


        registry.AddAlias( ModHackAliasIds::CustomVideoResolutionSupport,
                           ModHackIds::IncreasedVideoResolutionSupport );
        registry.AddAlias( ModHackAliasIds::CustomCarShopSupport,
                           ModHackIds::CustomShopSupport );
        registry.AddAlias( ModHackAliasIds::WalkerCameraDataBugFixTest,
                           ModHackIds::WalkerCameraDataSupport );
        registry.AddAlias( ModHackAliasIds::NoHitAndRuns,
                           ModHackIds::NoHitAndRun );

        for( std::size_t i = 0;
             i < sizeof( kDependencies ) / sizeof( kDependencies[ 0 ] ); ++i )
        {
            const std::string id = PathUtils::ToLowerAscii( kDependencies[ i ].id );
            const std::string dependency =
                PathUtils::ToLowerAscii( kDependencies[ i ].requiredHack );
            std::map< std::string, Entry >::iterator found = registry.m_Entries.find( id );
            if( found == registry.m_Entries.end() )
            {
                Entry entry;
                entry.id = id;
                found = registry.m_Entries.insert(
                    std::make_pair( id, entry ) ).first;
            }
            found->second.requiredHacks.push_back( dependency );
        }

        for( std::size_t i = 0;
             i < sizeof( kVisibleHacks ) / sizeof( kVisibleHacks[ 0 ] ); ++i )
        {
            const std::string id =
                PathUtils::ToLowerAscii( kVisibleHacks[ i ] );
            std::map< std::string, Entry >::iterator found =
                registry.m_Entries.find( id );
            if( found != registry.m_Entries.end() )
            {
                found->second.visibleInHacksTab = true;
                found->second.displayOrder = static_cast< int >( i );
            }
        }
        return registry;
    }

    void HackRegistry::Add( const Entry& entry )
    {
        Entry copy = entry;
        copy.id = PathUtils::ToLowerAscii( copy.id );
        if( copy.id.empty() )
        {
            return;
        }
        m_Entries[ copy.id ] = copy;
    }

    void HackRegistry::AddAlias( const std::string& alias, const std::string& canonical )
    {
        m_Aliases[ PathUtils::ToLowerAscii( alias ) ] =
            PathUtils::ToLowerAscii( canonical );
    }

    std::string HackRegistry::Canonical( const std::string& id ) const
    {
        std::string key = PathUtils::ToLowerAscii( id );
        // One level of aliasing is enough for the launcher metadata, but the
        // loop keeps chains safe.
        for( std::size_t depth = 0; depth < 8; ++depth )
        {
            const std::map< std::string, std::string >::const_iterator it =
                m_Aliases.find( key );
            if( it == m_Aliases.end() )
            {
                break;
            }
            key = it->second;
        }
        return key;
    }

    std::string CanonicalHackId( const std::string& id )
    {
        return HackRegistry::GetInstance().Canonical( id );
    }

    const HackRegistry::Entry* HackRegistry::Find( const std::string& id ) const
    {
        const std::map< std::string, Entry >::const_iterator it =
            m_Entries.find( Canonical( id ) );
        return it == m_Entries.end() ? NULL : &it->second;
    }

    std::vector< HackRegistry::Entry > HackRegistry::GetEntries() const
    {
        std::vector< Entry > result;
        result.reserve( m_Entries.size() );
        for( std::map< std::string, Entry >::const_iterator it = m_Entries.begin();
             it != m_Entries.end(); ++it )
        {
            result.push_back( it->second );
        }
        return result;
    }

    CapabilityStatus HackRegistry::GetStatus( const std::string& id ) const
    {
        const Entry* entry = Find( id );
        return entry != NULL ? entry->status : CapabilityStatus::Unsupported;
    }

    std::string HackRegistry::GetReason( const std::string& id ) const
    {
        const Entry* entry = Find( id );
        return entry != NULL ? entry->reason : std::string();
    }

    HackResolution HackRegistry::Resolve(
        const std::vector< std::string >& declared ) const
    {
        HackResolution out;
        std::vector< std::string > stack;
        std::map< std::string, bool > visiting;
        std::map< std::string, bool > added;

        for( std::size_t i = 0; i < declared.size(); ++i )
        {
            Visit( declared[ i ], std::string(), declared[ i ], true,
                   stack, visiting, added, out );
        }
        return out;
    }

    void HackRegistry::Visit( const std::string& id, const std::string& parent,
                              const std::string& declaredAs, bool direct,
                              std::vector< std::string >& stack,
                              std::map< std::string, bool >& visiting,
                              std::map< std::string, bool >& added,
                              HackResolution& out ) const
    {
        const std::string canonical = Canonical( id );
        if( canonical.empty() )
        {
            return;
        }

        // A node already on the current path closes a cycle.
        if( visiting.find( canonical ) != visiting.end() )
        {
            std::string cycle;
            bool started = false;
            for( std::size_t i = 0; i < stack.size(); ++i )
            {
                if( stack[ i ] == canonical )
                {
                    started = true;
                }
                if( started )
                {
                    cycle += stack[ i ];
                    cycle += " -> ";
                }
            }
            cycle += canonical;
            out.cycles.push_back( cycle );
            return;
        }

        if( added.find( canonical ) != added.end() )
        {
            // Already reported through another path. If the mod also names it
            // directly, keep the direct declaration (it is what the user
            // wrote in Meta.ini).
            if( direct )
            {
                for( std::size_t i = 0; i < out.requirements.size(); ++i )
                {
                    HackRequirement& existing = out.requirements[ i ];
                    if( existing.id == canonical )
                    {
                        existing.direct = true;
                        existing.declaredAs = declaredAs;
                        existing.parent.clear();
                        break;
                    }
                }
            }
            return;
        }
        added[ canonical ] = true;

        HackRequirement requirement;
        requirement.id = canonical;
        requirement.declaredAs = declaredAs;
        requirement.parent = parent;
        requirement.direct = direct;
        const Entry* entry = Find( canonical );
        requirement.status = entry != NULL ? entry->status
                                           : CapabilityStatus::Unsupported;
        out.requirements.push_back( requirement );

        if( entry == NULL )
        {
            return;
        }

        visiting[ canonical ] = true;
        stack.push_back( canonical );
        for( std::size_t i = 0; i < entry->requiredHacks.size(); ++i )
        {
            Visit( entry->requiredHacks[ i ], canonical, std::string(), false,
                   stack, visiting, added, out );
        }
        stack.pop_back();
        visiting.erase( canonical );
    }
}
