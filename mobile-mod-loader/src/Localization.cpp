// Generated from the reviewed translation tables in docs/translations/.
#include "Localization.h"

#include <atomic>
#include <cstring>

namespace MobileModLoader
{
    namespace Localization
    {
        namespace
        {
            std::atomic<int> sLanguage( static_cast< int >( Language::Spanish ) );

            struct TranslationEntry
            {
                const char* es;
                const char* en;
                const char* fr;
                const char* pt;
                const char* de;
            };

            const TranslationEntry kTranslations[] = {
                { "Mods", "Mods", "Mods", "Mods", "Mods" },
                { "Hacks", "Hacks", "Hacks", "Hacks", "Hacks" },
                { "Ajustes", "Settings", "Paramètres", "Configurações", "Einstellungen" },
                { "Acerca de", "About", "À propos", "Sobre", "Über" },
                { "Gestiona tus modificaciones", "Manage your mods", "Gère tes mods", "Gerencie seus mods", "Verwalte deine Mods" },
                { "Funciones del launcher disponibles", "Available launcher features", "Fonctionnalités du launcher disponibles", "Recursos do launcher disponíveis", "Verfügbare Launcher-Funktionen" },
                { "Personaliza el Mod Loader", "Customize Mod Loader", "Personnalise le Mod Loader", "Personalize o Mod Loader", "Personalisiere den Mod Loader" },
                { "Mobile Mod Loader", "Mobile Mod Loader", "Mobile Mod Loader", "Mobile Mod Loader", "Mobile Mod Loader" },
                { "Loader", "Loader", "Loader", "Loader", "Loader" },
                { "INICIAR JUEGO", "START GAME", "DÉMARRER LE JEU", "INICIAR JOGO", "SPIEL STARTEN" },
                { "MODS INSTALADOS", "INSTALLED MODS", "MODS INSTALLÉS", "MODS INSTALADOS", "INSTALLIERTE MODS" },
                { "%u HABILITADOS  ·  %u ERRORES", "%u ENABLED  ·  %u ERRORS", "%u ACTIVÉS  ·  %u ERREURS", "%u ATIVADOS  ·  %u ERROS", "%u AKTIVIERT  ·  %u FEHLER" },
                { "ACTUALIZAR", "REFRESH", "ACTUALISER", "ATUALIZAR", "AKTUALISIEREN" },
                { "ORDEN: ", "ORDER: ", "ORDRE : ", "ORDEM: ", "REIHENFOLGE: " },
                { "CARPETA MODS NO CONFIGURADA", "MODS FOLDER NOT CONFIGURED", "DOSSIER DE MODS NON CONFIGURÉ", "PASTA DE MODS NÃO CONFIGURADA", "MODS-ORDNER NICHT KONFIGURIERT" },
                { "NO SE PUDO DETERMINAR LA RUTA DEL JUEGO.", "COULD NOT DETERMINE THE GAME PATH.", "IMPOSSIBLE DE DÉTERMINER LE CHEMIN DU JEU.", "NÃO FOI POSSÍVEL DETERMINAR O CAMINHO DO JOGO.", "DER SPIELPFAD KONNTE NICHT FESTGELEGT WERDEN." },
                { "NO SE PUDO LEER LA CARPETA MODS", "COULD NOT READ THE MODS FOLDER", "IMPOSSIBLE DE LIRE LE DOSSIER DE MODS", "NÃO FOI POSSÍVEL LER A PASTA DE MODS", "DER MODS-ORDNER KONNTE NICHT GELESEN WERDEN" },
                { "NO HAY MODS PARA ESTE FILTRO", "NO MODS FOR THIS FILTER", "AUCUN MOD POUR CE FILTRE", "NENHUM MOD PARA ESTE FILTRO", "KEINE MODS FÜR DIESEN FILTER" },
                { "CAMBIA EL FILTRO PARA VER OTROS MODS.", "CHANGE THE FILTER TO SEE OTHER MODS.", "CHANGE LE FILTRE POUR VOIR D'AUTRES MODS.", "TROQUE O FILTRO PARA VER OUTROS MODS.", "ÄNDERE DEN FILTER, UM ANDERE MODS ZU SEHEN." },
                { "SIN ALMACENAMIENTO PARA GUARDAR PREFERENCIAS", "NO STORAGE TO SAVE PREFERENCES", "AUCUN STOCKAGE POUR ENREGISTRER LES PRÉFÉRENCES", "SEM ARMAZENAMENTO PARA SALVAR PREFERÊNCIAS", "KEIN SPEICHER ZUM SICHERN DER EINSTELLUNGEN" },
                { "VFS: ACTUALIZANDO...", "VFS: UPDATING...", "VFS : MISE À JOUR...", "VFS: ATUALIZANDO...", "VFS: AKTUALISIERUNG..." },
                { "VFS: NO ACTUALIZADO", "VFS: NOT UPDATED", "VFS : NON MIS À JOUR", "VFS: NÃO ATUALIZADO", "VFS: NICHT AKTUALISIERT" },
                { "VFS: NO ACTUALIZADO: ", "VFS: NOT UPDATED: ", "VFS : NON MIS À JOUR : ", "VFS: NÃO ATUALIZADO: ", "VFS: NICHT AKTUALISIERT: " },
                { "VFS: LISTO", "VFS: READY", "VFS : PRÊT", "VFS: PRONTO", "VFS: BEREIT" },
                { "TODOS", "ALL", "TOUS", "TODOS", "ALLE" },
                { "HABILITADOS", "ENABLED", "ACTIVÉS", "ATIVADOS", "AKTIVIERT" },
                { "NOMBRE", "NAME", "NOM", "NOME", "NAME" },
                { "AUTOR", "AUTHOR", "AUTEUR", "AUTOR", "AUTOR" },
                { "ARCHIVO", "FILE", "FICHIER", "ARQUIVO", "DATEI" },
                { "POR ", "BY ", "PAR ", "POR ", "VON " },
                { "HABILITADO", "ENABLED", "ACTIVÉ", "ATIVADO", "AKTIVIERT" },
                { "DESHABILITADO", "DISABLED", "DÉSACTIVÉ", "DESATIVADO", "DEAKTIVIERT" },
                { "  ·  ERROR", "  ·  ERROR", "  ·  ERROR", "  ·  ERROR", "  ·  FEHLER" },
                { "SIN DESCRIPCION.", "NO DESCRIPTION.", "AUCUNE DESCRIPTION.", "SEM DESCRIÇÃO.", "KEINE BESCHREIBUNG." },
                { "%s  ·  %u INCIDENCIAS", "%s  ·  %u ISSUES", "%s  ·  %u PROBLÈMES", "%s  ·  %u OCORRÊNCIAS", "%s  ·  %u PROBLEME" },
                { "Panel lateral compacto", "Compact sidebar", "Barre latérale compacte", "Barra lateral compacta", "Kompakte Seitenleiste" },
                { "Boton de dependencias", "Dependency button", "Bouton de dépendances", "Botão de dependências", "Abhängigkeitsbutton" },
                { "Carpeta de mods", "Mods folder", "Dossier de mods", "Pasta de mods", "Mods-Ordner" },
                { "Archivo de preferencias", "Preferences file", "Fichier de préférences", "Arquivo de preferências", "Einstellungsdatei" },
                { "Ajustes por mod", "Per-mod settings", "Paramètres par mod", "Configurações por mod", "Einstellungen pro Mod" },
                { "Muestra solo los iconos y deja mas espacio a la lista.", "Shows only the icons and leaves more room for the list.", "Affiche uniquement les icônes et laisse plus de place à la liste.", "Mostra apenas os ícones e deixa mais espaço para a lista.", "Zeigt nur die Symbole und lässt der Liste mehr Platz." },
                { "Muestra el boton de dependencias, hacks y conflictos en cada mod.", "Shows the dependencies, hacks and conflicts button on each mod.", "Affiche le bouton de dépendances, hacks et conflits sur chaque mod.", "Mostra o botão de dependências, hacks e conflitos em cada mod.", "Zeigt bei jedem Mod die Schaltfläche für Abhängigkeiten, Hacks und Konflikte an." },
                { "NO CONFIGURADA", "NOT CONFIGURED", "NON CONFIGURÉ", "NÃO CONFIGURADA", "NICHT KONFIGURIERT" },
                { "SIN ALMACENAMIENTO", "NO STORAGE", "AUCUN STOCKAGE", "SEM ARMAZENAMENTO", "KEIN SPEICHER" },
                { "SIN ALMACENAMIENTO PARA GUARDAR LA PREFERENCIA", "NO STORAGE TO SAVE THE PREFERENCE", "AUCUN STOCKAGE POUR ENREGISTRER LA PRÉFÉRENCE", "SEM ARMAZENAMENTO PARA SALVAR A PREFERÊNCIA", "KEIN SPEICHER ZUM SICHERN DER EINSTELLUNG" },
                { "ESTE MOD NO TIENE AJUSTES DISPONIBLES.", "THIS MOD HAS NO AVAILABLE SETTINGS.", "CE MOD N'A AUCUN PARAMÈTRE DISPONIBLE.", "ESTE MOD NÃO TEM CONFIGURAÇÕES DISPONÍVEIS.", "DIESER MOD HAT KEINE VERFÜGBAREN EINSTELLUNGEN." },
                { "ESTE HACK NO TIENE OPCIONES DISPONIBLES.", "THIS HACK HAS NO AVAILABLE OPTIONS.", "CE HACK N'A AUCUNE OPTION DISPONIBLE.", "ESTE HACK NÃO TEM OPÇÕES DISPONÍVEIS.", "DIESER HACK HAT KEINE VERFÜGBAREN OPTIONEN." },
                { "AJUSTES DEL HACK", "HACK SETTINGS", "PARAMÈTRES DU HACK", "CONFIGURAÇÕES DO HACK", "HACK-EINSTELLUNGEN" },
                { "AJUSTES DEL MOD", "MOD SETTINGS", "PARAMÈTRES DU MOD", "CONFIGURAÇÕES DO MOD", "MOD-EINSTELLUNGEN" },
                { "CERRAR", "CLOSE", "FERMER", "FECHAR", "SCHLIESSEN" },
                { "NO SE PUDO GUARDAR LA PREFERENCIA.", "COULD NOT SAVE THE PREFERENCE.", "IMPOSSIBLE D'ENREGISTRER LA PRÉFÉRENCE.", "NÃO FOI POSSÍVEL SALVAR A PREFERÊNCIA.", "DIE EINSTELLUNG KONNTE NICHT GESPEICHERT WERDEN." },
                { "NO SE PUDO GUARDAR EL HACK.", "COULD NOT SAVE THE HACK.", "IMPOSSIBLE D'ENREGISTRER LE HACK.", "NÃO FOI POSSÍVEL SALVAR O HACK.", "DER HACK KONNTE NICHT GESPEICHERT WERDEN." },
                { "Version", "Version", "Version", "Versão", "Version" },
                { "Hecho por", "Made by", "Créé par", "Feito por", "Erstellt von" },
                { "Juego", "Game", "Jeu", "Jogo", "Spiel" },
                { "Licencias y creditos", "Licenses and credits", "Licences et crédits", "Licenças e créditos", "Lizenzen und Credits" },
                { "The Simpsons: Hit & Run pertenece a sus titulares; este port comunitario no esta afiliado a ellos.", "The Simpsons: Hit & Run belongs to its respective rights holders; this community port is not affiliated with them.", "The Simpsons: Hit & Run appartient à ses ayants droit respectifs ; ce portage communautaire n'y est pas affilié.", "The Simpsons: Hit & Run pertence aos seus respectivos titulares; esta versão comunitária não é afiliada a eles.", "The Simpsons: Hit & Run gehört seinen jeweiligen Rechteinhabern; dieser Community-Port ist nicht mit ihnen verbunden." },
                { "Basado en Lucas' Simpsons Hit & Run Mod Launcher, desarrollado originalmente por Donut Team y Lucas Cardellini.", "Based on Lucas' Simpsons Hit & Run Mod Launcher, originally developed by Donut Team and Lucas Cardellini.", "Basé sur Lucas' Simpsons Hit & Run Mod Launcher, développé à l'origine par Donut Team et Lucas Cardellini.", "Baseado no Lucas' Simpsons Hit & Run Mod Launcher, desenvolvido originalmente pela Donut Team e por Lucas Cardellini.", "Basiert auf Lucas' Simpsons Hit & Run Mod Launcher, ursprünglich entwickelt von Donut Team und Lucas Cardellini." },
                { "NO APLICA", "NOT APPLICABLE", "NON APPLICABLE", "NÃO SE APLICA", "NICHT ANWENDBAR" },
                { "NO DISPONIBLE", "UNAVAILABLE", "INDISPONIBLE", "INDISPONÍVEL", "NICHT VERFÜGBAR" },
                { "Sin descripcion disponible.", "No description available.", "Aucune description disponible.", "Nenhuma descrição disponível.", "Keine Beschreibung verfügbar." },
                { "Activado por: ", "Enabled by: ", "Activé par : ", "Ativado por: ", "Aktiviert durch: " },
                { "Idioma", "Language", "Langue", "Idioma", "Sprache" },
                { "Cambia el idioma de la interfaz del Mod Loader.", "Changes the Mod Loader interface language.", "Change la langue de l'interface du Mod Loader.", "Altera o idioma da interface do Mod Loader.", "Ändert die Sprache der Mod-Loader-Oberfläche." },
                { "Deshabilita la posibilidad de introducir códigos de trucos.", "Disables the ability to enter cheat codes.", "Désactive la possibilité de saisir des codes de triche.", "Desativa a possibilidade de inserir códigos de trapaça.", "Deaktiviert die Eingabe von Cheat-Codes." },
                { "Permite realizar saltos dobles ilimitados mientras el personaje está en el aire.", "Allows unlimited double jumps while the character is in the air.", "Permet d'enchaîner des doubles sauts illimités tant que le personnage est en l'air.", "Permite realizar saltos duplos ilimitados enquanto o personagem está no ar.", "Erlaubt unbegrenzte Doppelsprünge, solange sich die Spielfigur in der Luft befindet." },
                { "Desactiva la cuenta regresiva.", "Disables the countdown timer.", "Désactive le compte à rebours.", "Desativa a contagem regressiva.", "Deaktiviert den Countdown." },
                { "Desbloquea todos los niveles y misiones.", "Unlocks all levels and missions.", "Débloque tous les niveaux et toutes les missions.", "Desbloqueia todos os níveis e missões.", "Schaltet alle Level und Missionen frei." },
                { "Desbloquea todos los atuendos.", "Unlocks all outfits.", "Débloque toutes les tenues.", "Desbloqueia todas as roupas.", "Schaltet alle Outfits frei." },
                { "Desbloquea todos los vehículos del juego.", "Unlocks all vehicles in the game.", "Débloque tous les véhicules du jeu.", "Desbloqueia todos os veículos do jogo.", "Schaltet alle Fahrzeuge im Spiel frei." },
                { "Desbloquea todos los mapas del modo de bonificación.", "Unlocks all bonus game maps.", "Débloque toutes les cartes du mode bonus.", "Desbloqueia todos os mapas do modo bônus.", "Schaltet alle Karten des Bonusspielmodus frei." },
                { "Permite cancelar el desplazamiento automático del personaje al inicio de una misión utilizando los controles de movimiento.", "Lets you cancel the character's automatic movement at the start of a mission using the movement controls.", "Permet d'annuler le déplacement automatique du personnage au début d'une mission avec les contrôles de déplacement.", "Permite cancelar o deslocamento automático do personagem no início de uma missão usando os controles de movimento.", "Ermöglicht es, die automatische Bewegung der Spielfigur zu Missionsbeginn mit den Bewegungstasten abzubrechen." },
                { "Hace que el juego funcione sin audio.", "Makes the game run without audio.", "Fait fonctionner le jeu sans audio.", "Faz o jogo funcionar sem áudio.", "Lässt das Spiel ohne Audio laufen." },
                { "Permite controlar la cámara orbital a pie con gestos táctiles o el stick derecho.", "Lets you control the on-foot orbit camera with touch gestures or the right stick.", "Permet de contrôler la caméra orbitale à pied avec des gestes tactiles ou le stick droit.", "Permite controlar a câmera orbital a pé com gestos de toque ou o analógico direito.", "Ermöglicht die Steuerung der Orbitalkamera zu Fuß per Touch-Gesten oder rechtem Stick." },
                { "Invierte la dirección de los controles de la cámara.", "Inverts the camera controls direction.", "Inverse la direction des contrôles de la caméra.", "Inverte a direção dos controles da câmera.", "Kehrt die Richtung der Kamerasteuerung um." },
                { "Activa una cámara libre controlable con gestos táctiles o el stick derecho, con botones FREE y NOCLIP.", "Enables a free camera controlled with touch gestures or the right stick, with FREE and NOCLIP buttons.", "Active une caméra libre contrôlable avec des gestes tactiles ou le stick droit, avec les boutons FREE et NOCLIP.", "Ativa uma câmera livre controlável com gestos de toque ou o analógico direito, com botões FREE e NOCLIP.", "Aktiviert eine freie Kamera, steuerbar per Touch-Gesten oder rechtem Stick, mit FREE- und NOCLIP-Schaltflächen." },
                { "Añade un balanceo suave a la cámara, configurable entre un ángulo mínimo y máximo.", "Adds a gentle camera sway, configurable between a minimum and maximum angle.", "Ajoute un léger balancement à la caméra, configurable entre un angle minimum et maximum.", "Adiciona um balanço suave à câmera, configurável entre um ângulo mínimo e máximo.", "Fügt der Kamera ein sanftes Schwanken hinzu, konfigurierbar zwischen einem Minimal- und Maximalwinkel." },
                { "Evita que el juego cargue automáticamente la partida guardada más reciente.", "Prevents the game from automatically loading the most recent save.", "Empêche le jeu de charger automatiquement la sauvegarde la plus récente.", "Impede que o jogo carregue automaticamente o save mais recente.", "Verhindert, dass das Spiel automatisch den neuesten Spielstand lädt." },
                { "Desactiva la posibilidad de guardar y cargar partidas.", "Disables the ability to save and load games.", "Désactive la possibilité de sauvegarder et charger des parties.", "Desativa a possibilidade de salvar e carregar partidas.", "Deaktiviert die Möglichkeit, Spielstände zu speichern und zu laden." },
                { "Permite que cada nivel tenga su propio contador de monedas.", "Gives each level its own coin counter.", "Permet à chaque niveau d'avoir son propre compteur de pièces.", "Permite que cada nível tenha seu próprio contador de moedas.", "Gibt jedem Level einen eigenen Münzzähler." },
                { "Permite volver a jugar las misiones de bonificación que ya hayas completado.", "Lets you replay bonus missions you have already completed.", "Permet de rejouer les missions bonus déjà terminées.", "Permite jogar novamente as missões de bônus que você já completou.", "Ermöglicht das erneute Spielen bereits abgeschlossener Bonusmissionen." },
                { "Permite omitir el menú principal e iniciar directamente un nivel, una misión específica o un mapa del modo de bonificación.", "Lets you skip the main menu and start directly in a level, specific mission or bonus game map.", "Permet de passer le menu principal et de démarrer directement un niveau, une mission précise ou une carte du mode bonus.", "Permite pular o menu principal e iniciar diretamente em um nível, missão específica ou mapa do modo bônus.", "Ermöglicht das Überspringen des Hauptmenüs und den direkten Start in einem Level, einer bestimmten Mission oder einer Bonusspielkarte." },
                { "Permite establecer la cantidad de monedas con las que comenzarás una partida nueva.", "Lets you set how many coins you start a new game with.", "Permet de définir le nombre de pièces avec lequel tu commences une nouvelle partie.", "Permite definir a quantidade de moedas com que você começa uma nova partida.", "Legt fest, mit wie vielen Münzen du ein neues Spiel beginnst." },
                { "Corrige varios errores del juego, como el cursor con proporciones incorrectas, las animaciones de dirección y giro, el crash al introducir trucos en el menú principal y la rotación de sombras e iconos del radar en objetos móviles.", "Fixes several game bugs, including the cursor with incorrect proportions, steering/sway animations, the crash when entering cheats in the main menu, and the rotation of shadows and radar icons on moving objects.", "Corrige plusieurs bugs du jeu, notamment le curseur aux proportions incorrectes, les animations de direction et de balancement, le crash lors de la saisie de codes de triche dans le menu principal et la rotation des ombres et icônes du radar sur les objets mobiles.", "Corrige vários bugs do jogo, como o cursor com proporções incorretas, as animações de direção e balanço, o travamento ao inserir códigos de trapaça no menu principal e a rotação das sombras e ícones do radar em objetos móveis.", "Behebt mehrere Spielfehler, darunter der Mauszeiger mit falschen Proportionen, die Lenk- und Schwankanimationen, den Absturz beim Eingeben von Cheats im Hauptmenü sowie die Drehung von Schatten und Radarsymbolen auf beweglichen Objekten." },
                { "Restaura el diálogo que aparece al destruir cámaras avispa.", "Restores the dialog that appears when destroying wasp cameras.", "Restaure le dialogue qui apparaît lorsqu'on détruit des caméras guêpe.", "Restaura o diálogo que aparece ao destruir câmeras de vespa.", "Stellt den Dialog wieder her, der beim Zerstören von Wespenkameras erscheint." },
                { "Permite activar y seleccionar cualquier nivel de antialiasing compatible con la gpu.", "Lets you enable and select any antialiasing level supported by the GPU.", "Permet d'activer et de choisir n'importe quel niveau d'anticrénelage compatible avec la GPU.", "Permite ativar e selecionar qualquer nível de antialiasing compatível com a GPU.", "Ermöglicht das Aktivieren und Auswählen jeder von der GPU unterstützten Antialiasing-Stufe." },
                { "Restaura el efecto de refracción del aerodeslizador del Profesor Frink, reproduciendo el efecto presente en las versiones de consola del juego.", "Restores the refraction effect of Professor Frink's hover car, reproducing the effect found in console versions of the game.", "Restaure l'effet de réfraction de l'aéroglisseur du professeur Frink, reproduisant l'effet présent dans les versions console du jeu.", "Restaura o efeito de refração do aerodeslizador do Professor Frink, reproduzindo o efeito presente nas versões de console do jogo.", "Stellt den Brechungseffekt von Professor Frinks Schwebefahrzeug wieder her und bildet den Effekt aus den Konsolenversionen des Spiels nach." },
                { "Activa los efectos de destellos de luz de las lentes.", "Enables lens flare effects.", "Active les effets de flare de lentille.", "Ativa os efeitos de brilho de lente.", "Aktiviert Lens-Flare-Effekte." },
                { "Mejora los reflejos de los vehículos al implementar nuevamente los mapas esféricos utilizados en las versiones de consola del juego. Esta implementación está basada en la versión de Xbox.", "Improves vehicle reflections by reimplementing the sphere maps used in console versions of the game. This implementation is based on the Xbox version.", "Améliore les reflets des véhicules en réimplémentant les cartes sphériques utilisées dans les versions console du jeu. Cette implémentation est basée sur la version Xbox.", "Melhora os reflexos dos veículos ao reimplementar os mapas esféricos usados nas versões de console do jogo. Esta implementação é baseada na versão de Xbox.", "Verbessert Fahrzeugreflexionen durch die Neuimplementierung der Kugelkarten aus den Konsolenversionen des Spiels. Diese Umsetzung basiert auf der Xbox-Version." },
                { "Limita los FPS del juego a una frecuencia configurable.", "Limits the game's FPS to a configurable rate.", "Limite les FPS du jeu à une fréquence configurable.", "Limita os FPS do jogo a uma taxa configurável.", "Begrenzt die FPS des Spiels auf eine konfigurierbare Rate." },
                { "Muestra un contador de FPS en pantalla.", "Shows an on-screen FPS counter.", "Affiche un compteur de FPS à l'écran.", "Mostra um contador de FPS na tela.", "Zeigt einen FPS-Zähler auf dem Bildschirm an." },
                { "Permite que el juego se adapte a diferentes proporciones de pantalla.", "Lets the game adapt to different screen aspect ratios.", "Permet au jeu de s'adapter à différents formats d'écran.", "Permite que o jogo se adapte a diferentes proporções de tela.", "Ermöglicht die Anpassung des Spiels an verschiedene Bildschirmseitenverhältnisse." },
                { "Permite aplicar bandas laterales o superiores para mostrar el juego en una proporcion de aspecto concreta.", "Lets you apply side or top/bottom bars to display the game at a specific aspect ratio.", "Permet d'appliquer des bandes latérales ou supérieures et inférieures pour afficher le jeu dans un format précis.", "Permite aplicar barras laterais ou superiores e inferiores para exibir o jogo em uma proporção de aspecto específica.", "Ermöglicht Seiten- oder obere/untere Balken, um das Spiel in einem bestimmten Seitenverhältnis anzuzeigen." },
                { "Permite saltar mientras te encuentras dentro de los edificios.", "Lets you jump while inside buildings.", "Permet de sauter à l'intérieur des bâtiments.", "Permite pular enquanto você está dentro dos prédios.", "Ermöglicht das Springen in Gebäuden." },
                { "Permite patear a los personajes mientras te encuentras dentro de los edificios.", "Lets you kick characters while inside buildings.", "Permet de donner des coups de pied aux personnages à l'intérieur des bâtiments.", "Permite chutar personagens enquanto você está dentro dos prédios.", "Ermöglicht das Treten von Figuren in Gebäuden." },
                { "Permite correr mientras te encuentras dentro de los edificios.", "Lets you sprint while inside buildings.", "Permet de sprinter à l'intérieur des bâtiments.", "Permite correr enquanto você está dentro dos prédios.", "Ermöglicht das Sprinten in Gebäuden." },
                { "Desactiva los videos que aparecen después de la pantalla de licencia y al comenzar una partida nueva.", "Disables the videos that appear after the license screen and when starting a new game.", "Désactive les vidéos qui apparaissent après l'écran de licence et au début d'une nouvelle partie.", "Desativa os vídeos que aparecem depois da tela de licença e ao iniciar uma nova partida.", "Deaktiviert die Videos nach dem Lizenzbildschirm und beim Start eines neuen Spiels." },
                { "Permite omitir el video de introducción del juego, así como los videos de las misiones que todavía no hayas visto.", "Lets you skip the game's intro video as well as mission videos you haven't watched yet.", "Permet de passer la vidéo d'introduction du jeu ainsi que les vidéos de mission que tu n'as pas encore vues.", "Permite pular o vídeo de introdução do jogo e os vídeos de missões que você ainda não assistiu.", "Ermöglicht das Überspringen des Intro-Videos sowie von Missionsvideos, die du noch nicht gesehen hast." },
                { "Permite omitir las cámaras de inicio de misión, de carreras callejeras y del modo de bonificación.", "Lets you skip mission, street race and bonus game starting cameras.", "Permet de passer les caméras de début de mission, de course de rue et du mode bonus.", "Permite pular as câmeras de início de missão, de corridas de rua e do modo bônus.", "Ermöglicht das Überspringen der Startkameras von Missionen, Straßenrennen und dem Bonusspielmodus." },
                { "Permite que los vehículos puedan dar vueltas en el aire.", "Lets vehicles flip in the air.", "Permet aux véhicules de faire des tonneaux en l'air.", "Permite que os veículos capotem no ar.", "Ermöglicht Fahrzeugen, sich in der Luft zu überschlagen." },
                { "Elimina los 3 segundos de espera antes de que el personaje salga automáticamente de su vehículo cuando está a punto de explotar.", "Removes the 3-second delay before the character automatically exits a vehicle that is about to explode.", "Supprime les 3 secondes d'attente avant que le personnage sorte automatiquement d'un véhicule sur le point d'exploser.", "Remove os 3 segundos de espera antes de o personagem sair automaticamente do veículo que está prestes a explodir.", "Entfernt die 3 Sekunden Wartezeit, bevor die Spielfigur automatisch aus einem Fahrzeug aussteigt, das explodieren wird." },
                { "Evita que el juego reinicie los vehículos que superen los 720 km/h.", "Prevents the game from resetting vehicles that exceed 720 km/h.", "Empêche le jeu de réinitialiser les véhicules dépassant 720 km/h.", "Impede que o jogo reinicie veículos que ultrapassem 720 km/h.", "Verhindert, dass das Spiel Fahrzeuge zurücksetzt, die schneller als 720 km/h sind." },
                { "Hace que el vehículo del jugador sea destruido al recibir un solo impacto de determinados tipos de objetos configurables.", "Makes the player's vehicle get destroyed from a single hit from certain configurable object types.", "Fait que le véhicule du joueur soit détruit dès un seul impact de certains types d'objets configurables.", "Faz o veículo do jogador ser destruído com um único impacto de determinados tipos de objetos configuráveis.", "Bewirkt, dass das Fahrzeug des Spielers bei einem einzigen Treffer bestimmter konfigurierbarer Objekttypen zerstört wird." },
                { "Desactiva la aparición de monedas en el mundo, pero no hace que las recompensas sean gratuitas.", "Disables coin spawning in the world, but does not make rewards free.", "Désactive l'apparition des pièces dans le monde, sans rendre les récompenses gratuites.", "Desativa o aparecimento de moedas no mundo, mas não torna as recompensas gratuitas.", "Deaktiviert das Erscheinen von Münzen in der Welt, macht Belohnungen aber nicht kostenlos." },
                { "Desactiva las bromas y situaciones cómicas interactivas del mundo.", "Disables interactive world gags and comedic situations.", "Désactive les gags et situations comiques interactives du monde.", "Desativa as piadas e situações cômicas interativas do mundo.", "Deaktiviert interaktive Gags und komische Situationen in der Welt." },
                { "Desactiva la música especial que suena durante una persecución de Hit & Run.", "Disables the special music that plays during a Hit & Run chase.", "Désactive la musique spéciale qui joue pendant une poursuite Hit & Run.", "Desativa a música especial que toca durante uma perseguição Hit & Run.", "Deaktiviert die spezielle Musik während einer Hit-&-Run-Verfolgungsjagd." },
                { "Desactiva la posibilidad de que se produzcan persecuciones de Hit & Run.", "Disables the possibility of Hit & Run chases.", "Désactive la possibilité de déclencher des poursuites Hit & Run.", "Desativa a possibilidade de ocorrerem perseguições Hit & Run.", "Deaktiviert die Möglichkeit von Hit-&-Run-Verfolgungsjagden." },
                { "Desactiva la aparición de peatones en el mundo.", "Disables pedestrian spawning in the world.", "Désactive l'apparition des piétons dans le monde.", "Desativa o aparecimento de pedestres no mundo.", "Deaktiviert das Erscheinen von Fußgängern in der Welt." },
                { "Desactiva los conductores suprimidos del juego.", "Disables the game's suppressed drivers.", "Désactive les conducteurs supprimés du jeu.", "Desativa os motoristas suprimidos do jogo.", "Deaktiviert die unterdrückten Fahrer im Spiel." },
                { "Desactiva la aparición de tráfico en el mundo.", "Disables traffic spawning in the world.", "Désactive l'apparition de la circulation dans le monde.", "Desativa o aparecimento de trânsito no mundo.", "Deaktiviert das Erscheinen von Verkehr in der Welt." },
                { "Desactiva la aparición de llaves inglesas en el mundo.", "Disables wrench spawning in the world.", "Désactive l'apparition des clés anglaises dans le monde.", "Desativa o aparecimento de chaves inglesas no mundo.", "Deaktiviert das Erscheinen von Schraubenschlüsseln in der Welt." },
                { "DIAGNOSTICO", "DIAGNOSTIC", "DIAGNOSTIC", "DIAGNÓSTICO", "DIAGNOSE" },
                { "REQUISITO CUMPLIDO", "REQUIREMENT MET", "EXIGENCE SATISFAITE", "REQUISITO ATENDIDO", "ANFORDERUNG ERFÜLLT" },
                { "REQUISITO PARCIALMENTE CUMPLIDO", "REQUIREMENT PARTIALLY MET", "EXIGENCE PARTIELLEMENT SATISFAITE", "REQUISITO PARCIALMENTE ATENDIDO", "ANFORDERUNG TEILWEISE ERFÜLLT" },
                { "REQUISITO NO DISPONIBLE", "REQUIREMENT UNAVAILABLE", "EXIGENCE INDISPONIBLE", "REQUISITO INDISPONÍVEL", "ANFORDERUNG NICHT VERFÜGBAR" },
                { "REQUISITO NO APLICABLE", "REQUIREMENT NOT APPLICABLE", "EXIGENCE NON APPLICABLE", "REQUISITO NÃO APLICÁVEL", "ANFORDERUNG NICHT ANWENDBAR" },
                { "REQUISITO REQUERIDO FALTANTE", "REQUIRED REQUIREMENT MISSING", "EXIGENCE REQUISE MANQUANTE", "REQUISITO OBRIGATÓRIO AUSENTE", "ERFORDERLICHE ANFORDERUNG FEHLT" },
                { "REQUISITO DESHABILITADO", "REQUIREMENT DISABLED", "EXIGENCE DÉSACTIVÉE", "REQUISITO DESATIVADO", "ANFORDERUNG DEAKTIVIERT" },
                { "REQUISITO NO UTILIZABLE", "REQUIREMENT UNUSABLE", "EXIGENCE INUTILISABLE", "REQUISITO INUTILIZÁVEL", "ANFORDERUNG NICHT VERWENDBAR" },
                { "REQUISITO AMBIGUO", "REQUIREMENT AMBIGUOUS", "EXIGENCE AMBIGUË", "REQUISITO AMBÍGUO", "ANFORDERUNG MEHRDEUTIG" },
                { "REQUISITO OPCIONAL FALTANTE", "OPTIONAL REQUIREMENT MISSING", "EXIGENCE OPTIONNELLE MANQUANTE", "REQUISITO OPCIONAL AUSENTE", "OPTIONALE ANFORDERUNG FEHLT" },
                { "CICLO DE DEPENDENCIAS", "DEPENDENCY CYCLE", "CYCLE DE DÉPENDANCES", "CICLO DE DEPENDÊNCIAS", "ABHÄNGIGKEITSSCHLEIFE" },
                { "CONFLICTO ENTRE MODS", "MOD CONFLICT", "CONFLIT ENTRE MODS", "CONFLITO ENTRE MODS", "MOD-KONFLIKT" },
                { "CONFLICTO ENTRE HACKS", "HACK CONFLICT", "CONFLIT ENTRE HACKS", "CONFLITO ENTRE HACKS", "HACK-KONFLIKT" },
                { "REFERENCIA DE CONFLICTO FALTANTE", "MISSING CONFLICT REFERENCE", "RÉFÉRENCE DE CONFLIT MANQUANTE", "REFERÊNCIA DE CONFLITO AUSENTE", "FEHLENDE KONFLIKTREFERENZ" },
                { "REFERENCIA DE CONFLICTO AMBIGUA", "AMBIGUOUS CONFLICT REFERENCE", "RÉFÉRENCE DE CONFLIT AMBIGUË", "REFERÊNCIA DE CONFLITO AMBÍGUA", "MEHRDEUTIGE KONFLIKTREFERENZ" },
                { " [OPCIONAL]", " [OPTIONAL]", " [OPTIONNEL]", " [OPCIONAL]", " [OPTIONAL]" },
                { " [REQUERIDO]", " [REQUIRED]", " [REQUIS]", " [OBRIGATÓRIO]", " [ERFORDERLICH]" },
                { "RAIZ DESCONOCIDA", "UNKNOWN ROOT", "RACINE INCONNUE", "RAIZ DESCONHECIDA", "UNBEKANNTE WURZEL" },
                { "SOLO METADATOS", "METADATA ONLY", "MÉTADONNÉES UNIQUEMENT", "SOMENTE METADADOS", "NUR METADATEN" },
                { "ENTRADA IGNORADA CONOCIDA", "KNOWN IGNORED ENTRY", "ENTRÉE IGNORÉE CONNUE", "ENTRADA IGNORADA CONHECIDA", "BEKANNTER IGNORIERTER EINTRAG" },
                { "ESPACIO LUA PRIVADO", "PRIVATE LUA NAMESPACE", "ESPACE LUA PRIVÉ", "ESPAÇO LUA PRIVADO", "PRIVATER LUA-NAMENSRAUM" },
                { "ARCHIVO DE INICIO LUA", "LUA INIT FILE", "FICHIER D'INIT LUA", "ARQUIVO DE INÍCIO LUA", "LUA-INIT-DATEI" },
                { "ARCHIVO DE TEXTO", "TEXT FILE", "FICHIER TEXTE", "ARQUIVO DE TEXTO", "TEXTDATEI" },
                { "CONFIGURACION DE HACK", "HACK CONFIGURATION", "CONFIGURATION DE HACK", "CONFIGURAÇÃO DE HACK", "HACK-KONFIGURATION" },
                { "ARCHIVO MONTADO EN EL VFS", "FILE MOUNTED IN VFS", "FICHIER MONTÉ DANS LE VFS", "ARQUIVO MONTADO NO VFS", "IM VFS EINGEHÄNGTE DATEI" },
                { "ARCHIVO PROTEGIDO", "PROTECTED FILE", "FICHIER PROTÉGÉ", "ARQUIVO PROTEGIDO", "GESCHÜTZTE DATEI" },
                { "RUTA INSEGURA EN EL ARCHIVO", "UNSAFE PATH IN ARCHIVE", "CHEMIN NON SÛR DANS L'ARCHIVE", "CAMINHO INSEGURO NO ARQUIVO", "UNSICHERER PFAD IM ARCHIV" },
                { "RUTA VIRTUAL INSEGURA", "UNSAFE VIRTUAL PATH", "CHEMIN VIRTUEL NON SÛR", "CAMINHO VIRTUAL INSEGURO", "UNSICHERER VIRTUELLER PFAD" },
                { "RUTA DUPLICADA EN EL MOD", "DUPLICATE PATH IN MOD", "CHEMIN EN DOUBLE DANS LE MOD", "CAMINHO DUPLICADO NO MOD", "DOPPELTER PFAD IM MOD" },
                { "LIMITE DE TEXTOS PERSONALIZADOS", "CUSTOM TEXT LIMIT", "LIMITE DE TEXTES PERSONNALISÉS", "LIMITE DE TEXTOS PERSONALIZADOS", "LIMIT FÜR BENUTZERDEFINIERTE TEXTE" },
                { "TEXTO PERSONALIZADO DEMASIADO GRANDE", "CUSTOM TEXT TOO LARGE", "TEXTE PERSONNALISÉ TROP VOLUMINEUX", "TEXTO PERSONALIZADO MUITO GRANDE", "BENUTZERDEFINIERTER TEXT ZU GROSS" },
                { "TEXTO PERSONALIZADO ILEGIBLE", "CUSTOM TEXT UNREADABLE", "TEXTE PERSONNALISÉ ILLISIBLE", "TEXTO PERSONALIZADO ILEGÍVEL", "BENUTZERDEFINIERTER TEXT UNLESBAR" },
                { "LIMITE DE ARCHIVOS DE HACK", "HACK FILE LIMIT", "LIMITE DE FICHIERS DE HACK", "LIMITE DE ARQUIVOS DE HACK", "HACK-DATEILIMIT" },
                { "ARCHIVO DE HACK DEMASIADO GRANDE", "HACK FILE TOO LARGE", "FICHIER DE HACK TROP VOLUMINEUX", "ARQUIVO DE HACK MUITO GRANDE", "HACK-DATEI ZU GROSS" },
                { "ARCHIVO DE HACK ILEGIBLE", "HACK FILE UNREADABLE", "FICHIER DE HACK ILLISIBLE", "ARQUIVO DE HACK ILEGÍVEL", "HACK-DATEI UNLESBAR" },
                { "SCRIPT DE RECOMPENSA DEMASIADO GRANDE", "REWARD SCRIPT TOO LARGE", "SCRIPT DE RÉCOMPENSE TROP VOLUMINEUX", "SCRIPT DE RECOMPENSA MUITO GRANDE", "BELOHNUNGSSKRIPT ZU GROSS" },
                { "SCRIPT DE RECOMPENSA ILEGIBLE", "REWARD SCRIPT UNREADABLE", "SCRIPT DE RÉCOMPENSE ILLISIBLE", "SCRIPT DE RECOMPENSA ILEGÍVEL", "BELOHNUNGSSKRIPT UNLESBAR" },
                { "CONTENIDO BLOQUEADO", "BLOCKED CONTENT", "CONTENU BLOQUÉ", "CONTEÚDO BLOQUEADO", "GESPERRTER INHALT" },
                { "CUSTOMFILES.INI ILEGIBLE", "CUSTOMFILES.INI UNREADABLE", "CUSTOMFILES.INI ILLISIBLE", "CUSTOMFILES.INI ILEGÍVEL", "CUSTOMFILES.INI UNLESBAR" },
                { "REDIRECCION INSEGURA EN CUSTOMFILES", "UNSAFE REDIRECT IN CUSTOMFILES", "REDIRECTION NON SÛRE DANS CUSTOMFILES", "REDIRECIONAMENTO INSEGURO EM CUSTOMFILES", "UNSICHERE WEITERLEITUNG IN CUSTOMFILES" },
                { "HANDLER INSEGURO EN CUSTOMFILES", "UNSAFE HANDLER IN CUSTOMFILES", "HANDLER NON SÛR DANS CUSTOMFILES", "HANDLER INSEGURO EM CUSTOMFILES", "UNSICHERER HANDLER IN CUSTOMFILES" },
                { "HALLAZGO DE CONTENIDO", "CONTENT FINDING", "CONSTAT DE CONTENU", "OCORRÊNCIA DE CONTEÚDO", "INHALTSBEFUND" },
                { "IDENTIDAD DUPLICADA EN EL INVENTARIO", "DUPLICATE IDENTITY IN INVENTORY", "IDENTITÉ EN DOUBLE DANS L'INVENTAIRE", "IDENTIDADE DUPLICADA NO INVENTÁRIO", "DOPPELTE IDENTITÄT IM INVENTAR" },
                { "IDENTIDAD DUPLICADA EN EL SNAPSHOT", "DUPLICATE IDENTITY IN SNAPSHOT", "IDENTITÉ EN DOUBLE DANS LE SNAPSHOT", "IDENTIDADE DUPLICADA NO SNAPSHOT", "DOPPELTE IDENTITÄT IM SNAPSHOT" },
                { "MOD HABILITADO AUSENTE DEL SNAPSHOT", "ENABLED MOD MISSING FROM SNAPSHOT", "MOD ACTIVÉ ABSENT DU SNAPSHOT", "MOD ATIVADO AUSENTE DO SNAPSHOT", "AKTIVIERTER MOD FEHLT IM SNAPSHOT" },
                { "CONTENIDO SIN MOD HABILITADO", "CONTENT WITHOUT ENABLED MOD", "CONTENU SANS MOD ACTIVÉ", "CONTEÚDO SEM MOD ATIVADO", "INHALT OHNE AKTIVIERTEN MOD" },
                { "INCONSISTENCIA", "INCONSISTENCY", "INCOHÉRENCE", "INCONSISTÊNCIA", "INKONSISTENZ" },
                { "RUTA VFS MONTADA", "MOUNTED VFS PATH", "CHEMIN VFS MONTÉ", "CAMINHO VFS MONTADO", "EINGEHÄNGTER VFS-PFAD" },
                { "ARCHIVO DE TEXTO PERSONALIZADO", "CUSTOM TEXT FILE", "FICHIER TEXTE PERSONNALISÉ", "ARQUIVO DE TEXTO PERSONALIZADO", "BENUTZERDEFINIERTE TEXTDATEI" },
                { "ESPACIO PRIVADO DEL MOD", "PRIVATE MOD NAMESPACE", "ESPACE PRIVÉ DU MOD", "ESPAÇO PRIVADO DO MOD", "PRIVATER MOD-NAMENSRAUM" },
                { "COLISION", "COLLISION", "COLLISION", "COLISÃO", "KOLLISION" },
                { "COEXISTE", "COEXISTS", "COEXISTE", "COEXISTE", "KOEXISTIERT" },
                { "FUSIONABLE", "MERGEABLE", "FUSIONNABLE", "FUSIONÁVEL", "ZUSAMMENFÜHRBAR" },
                { "REEMPLAZO", "REPLACEMENT", "REMPLACEMENT", "SUBSTITUIÇÃO", "ERSETZUNG" },
                { "POSIBLE INCOMPATIBILIDAD", "POSSIBLE INCOMPATIBILITY", "INCOMPATIBILITÉ POSSIBLE", "POSSÍVEL INCOMPATIBILIDADE", "MÖGLICHE INKOMPATIBILITÄT" },
                { "INDETERMINADO", "UNDETERMINED", "INDÉTERMINÉ", "INDETERMINADO", "UNBESTIMMT" },
                { "GANADOR POR PRIORIDAD", "PRIORITY WINNER", "GAGNANT PAR PRIORITÉ", "VENCEDOR POR PRIORIDADE", "PRIORITÄTSGEWINNER" },
                { "FUSION POR CLAVE", "MERGED BY KEY", "FUSION PAR CLÉ", "FUSÃO POR CHAVE", "NACH SCHLÜSSEL ZUSAMMENGEFÜHRT" },
                { "COMPUESTO", "COMPOSED", "COMPOSÉ", "COMPOSTO", "ZUSAMMENGESETZT" },
                { "SUPRIMIDO / NO PUBLICADO", "SUPPRESSED / NOT PUBLISHED", "SUPPRIMÉ / NON PUBLIÉ", "SUPRIMIDO / NÃO PUBLICADO", "UNTERDRÜCKT / NICHT VERÖFFENTLICHT" },
                { "ESPACIO PRIVADO POR MOD", "PER-MOD PRIVATE NAMESPACE", "ESPACE PRIVÉ PAR MOD", "ESPAÇO PRIVADO POR MOD", "PRIVATER NAMENSRAUM PRO MOD" },
                { "ERROR", "ERROR", "ERROR", "ERRO", "FEHLER" },
                { "AVISO", "WARNING", "AVERTISSEMENT", "AVISO", "WARNUNG" },
                { "INFO", "INFO", "INFO", "INFO", "INFO" },
                { "NEUTRO", "NEUTRAL", "NEUTRE", "NEUTRO", "NEUTRAL" },
                { "PROBLEMAS DE CONSISTENCIA", "CONSISTENCY ISSUES", "PROBLÈMES DE COHÉRENCE", "PROBLEMAS DE CONSISTÊNCIA", "KONSISTENZPROBLEME" },
                { "DEPENDENCIAS, HACKS Y CONFLICTOS", "DEPENDENCIES, HACKS AND CONFLICTS", "DÉPENDANCES, HACKS ET CONFLITS", "DEPENDÊNCIAS, HACKS E CONFLITOS", "ABHÄNGIGKEITEN, HACKS UND KONFLIKTE" },
                { "COLISIONES Y PARTICIPANTES", "COLLISIONS AND PARTICIPANTS", "COLLISIONS ET PARTICIPANTS", "COLISÕES E PARTICIPANTES", "KOLLISIONEN UND BETEILIGTE" },
                { "HALLAZGOS DE CONTENIDO", "CONTENT FINDINGS", "CONSTATS DE CONTENU", "OCORRÊNCIAS DE CONTEÚDO", "INHALTSBEFUNDE" },
                { "COMPATIBILIDAD", "COMPATIBILITY", "COMPATIBILITÉ", "COMPATIBILIDADE", "KOMPATIBILITÄT" },
                { "GANADOR", "WINNER", "GAGNANT", "VENCEDOR", "GEWINNER" },
                { "PROVEEDOR COEXISTENTE", "COEXISTING PROVIDER", "FOURNISSEUR COEXISTANT", "PROVEDOR COEXISTENTE", "KOEXISTIERENDER ANBIETER" },
                { "DESPLAZADO", "SHADOWED", "ÉCARTÉ", "SUPLANTADO", "VERDRÄNGT" },
                { "COLISIONES VFS NO CALCULADAS", "VFS COLLISIONS NOT CALCULATED", "COLLISIONS VFS NON CALCULÉES", "COLISÕES VFS NÃO CALCULADAS", "VFS-KOLLISIONEN NICHT BERECHNET" },
                { "SIN INCIDENCIAS", "NO ISSUES", "AUCUN PROBLÈME", "SEM OCORRÊNCIAS", "KEINE PROBLEME" },
                { "MOD INVALIDO", "INVALID MOD", "MOD INVALIDE", "MOD INVÁLIDO", "UNGÜLTIGER MOD" },
                { "MOD DESHABILITADO", "DISABLED MOD", "MOD DÉSACTIVÉ", "MOD DESATIVADO", "DEAKTIVIERTER MOD" },
                { "PARTICIPANTE", "PARTICIPANT", "PARTICIPANT", "PARTICIPANTE", "BETEILIGTER" },
                { " CONSISTENCIA", " CONSISTENCY", " COHÉRENCE", " CONSISTÊNCIA", " KONSISTENZ" },
                { "Ruta: ", "Path: ", "Chemin : ", "Caminho: ", "Pfad: " },
                { "Mod relacionado: ", "Related mod: ", "Mod concerné : ", "Mod relacionado: ", "Zugehöriger Mod: " },
                { "Hack relacionado: ", "Related hack: ", "Hack concerné : ", "Hack relacionado: ", "Zugehöriger Hack: " },
                { "Candidatos: ", "Candidates: ", "Candidats : ", "Candidatos: ", "Kandidaten: " },
                { "Clase: ", "Class: ", "Classe : ", "Classe: ", "Klasse: " },
                { "Resolucion: ", "Resolution: ", "Résolution : ", "Resolução: ", "Lösung: " },
                { "Conflicto VFS #", "VFS conflict #", "Conflit VFS #", "Conflito VFS #", "VFS-Konflikt #" },
                { "Rol: ", "Role: ", "Rôle : ", "Papel: ", "Rolle: " },
                { "Mod #", "Mod #", "Mod #", "Mod #", "Mod #" },
                { "Contenido #", "Content #", "Contenu #", "Conteúdo #", "Inhalt #" },
                { "Entrada: ", "Entry: ", "Entrée : ", "Entrada: ", "Eintrag: " },
                { "El inventario y el snapshot publicado no coinciden; no se interpreta la ausencia de colisiones como compatibilidad.", "The inventory and the published snapshot do not match; the absence of collisions is not interpreted as compatibility.", "L'inventaire et l'instantané publié ne correspondent pas ; l'absence de collisions n'est pas interprétée comme une compatibilité.", "O inventário e o snapshot publicado não coincidem; a ausência de colisões não é interpretada como compatibilidade.", "Inventar und veröffentlichter Snapshot stimmen nicht überein; das Fehlen von Kollisionen wird nicht als Kompatibilität gewertet." },
                { "No se encontraron dependencias, conflictos, colisiones ni hallazgos que reportar.", "No dependencies, conflicts, collisions or findings were found to report.", "Aucune dépendance, conflit, collision ou constat à signaler n'a été trouvé.", "Não foram encontradas dependências, conflitos, colisões ou ocorrências para relatar.", "Es wurden keine Abhängigkeiten, Konflikte, Kollisionen oder Befunde zur Meldung gefunden." },
                { "El escaner rechazo este archivo; no se monta en el snapshot VFS.", "The scanner rejected this file; it is not mounted in the VFS snapshot.", "Le scanner a rejeté ce fichier ; il n'est pas monté dans l'instantané VFS.", "O scanner rejeitou este arquivo; ele não é montado no snapshot VFS.", "Der Scanner hat diese Datei abgelehnt; sie wird nicht im VFS-Snapshot eingebunden." },
                { "El mod esta deshabilitado y no se monta en el snapshot VFS.", "The mod is disabled and is not mounted in the VFS snapshot.", "Le mod est désactivé et n'est pas monté dans l'instantané VFS.", "O mod está desativado e não é montado no snapshot VFS.", "Der Mod ist deaktiviert und wird nicht im VFS-Snapshot eingebunden." },
                { "INFORME DE COMPATIBILIDAD", "COMPATIBILITY REPORT", "RAPPORT DE COMPATIBILITÉ", "RELATÓRIO DE COMPATIBILIDADE", "KOMPATIBILITÄTSBERICHT" },
                { "ERRORES %u  ·  AVISOS %u  ·  INDETERMINADOS %u  ·  COEXISTEN %u  ·  REEMPLAZOS %u  ·  FUSIONES %u  ·  CONSISTENCIA %u", "ERRORS %u  ·  WARNINGS %u  ·  UNDETERMINED %u  ·  COEXISTING %u  ·  REPLACEMENTS %u  ·  MERGES %u  ·  CONSISTENCY %u", "ERREURS %u  ·  AVERTISSEMENTS %u  ·  INDÉTERMINÉS %u  ·  COEXISTANTS %u  ·  REMPLACEMENTS %u  ·  FUSIONS %u  ·  COHÉRENCE %u", "ERROS %u  ·  AVISOS %u  ·  INDETERMINADOS %u  ·  COEXISTENTES %u  ·  SUBSTITUIÇÕES %u  ·  FUSÕES %u  ·  CONSISTÊNCIA %u", "FEHLER %u  ·  WARNUNGEN %u  ·  UNBESTIMMT %u  ·  KOEXISTIEREND %u  ·  ERSETZUNGEN %u  ·  ZUSAMMENFÜHRUNGEN %u  ·  KONSISTENZ %u" },
                { "Modo de reinicio de giro X", "X rotation reset mode", "Mode de réinitialisation de la rotation X", "Modo de redefinição de rotação X", "X-Rotations-Reset-Modus" },
                { "Nunca", "Never", "Jamais", "Nunca", "Nie" },
                { "Al moverse", "When moving", "En mouvement", "Ao se mover", "Beim Bewegen" },
                { "Siempre", "Always", "Toujours", "Sempre", "Immer" },
                { "Sensibilidad X", "X sensitivity", "Sensibilité X", "Sensibilidade X", "X-Empfindlichkeit" },
                { "Sensibilidad Y", "Y sensitivity", "Sensibilité Y", "Sensibilidade Y", "Y-Empfindlichkeit" },
                { "Sensibilidad Z", "Z sensitivity", "Sensibilité Z", "Sensibilidade Z", "Z-Empfindlichkeit" },
                { "Mantener rotacion al moverse", "Keep rotation while moving", "Conserver la rotation en mouvement", "Manter rotação ao se mover", "Rotation beim Bewegen beibehalten" },
                { "Mantener objetivo al moverse", "Keep target while moving", "Conserver la cible en mouvement", "Manter alvo ao se mover", "Ziel beim Bewegen beibehalten" },
                { "Sin camara a pie en el aire", "No on-foot camera in the air", "Pas de caméra à pied en l'air", "Sem câmera a pé no ar", "Keine Fußgängerkamera in der Luft" },
                { "Suavizar zoom", "Smooth zoom", "Lisser le zoom", "Suavizar zoom", "Zoom glätten" },
                { "Permitir jugador oculto", "Allow obscured player", "Autoriser le joueur masqué", "Permitir jogador oculto", "Verdeckten Spieler erlauben" },
                { "Eje Y para gamepad", "Y axis for gamepad", "Axe Y pour manette", "Eixo Y para gamepad", "Y-Achse für Gamepad" },
                { "Sensibilidad Y gamepad", "Gamepad Y sensitivity", "Sensibilité Y manette", "Sensibilidade Y do gamepad", "Gamepad-Y-Empfindlichkeit" },
                { "Velocidad de movimiento", "Movement speed", "Vitesse de déplacement", "Velocidade de movimento", "Bewegungsgeschwindigkeit" },
                { "Velocidad de giro", "Turn speed", "Vitesse de rotation", "Velocidade de rotação", "Drehgeschwindigkeit" },
                { "Velocidad de zoom", "Zoom speed", "Vitesse de zoom", "Velocidade do zoom", "Zoomgeschwindigkeit" },
                { "Invertir giro horizontal boca abajo", "Invert horizontal rotation when upside down", "Inverser la rotation horizontale en position inversée", "Inverter rotação horizontal de cabeça para baixo", "Horizontale Drehung kopfüber umkehren" },
                { "Giro respeta balanceo", "Rotation respects roll", "La rotation respecte le roulis", "Rotação respeita rolagem", "Drehung berücksichtigt Rollwinkel" },
                { "Angulo minimo", "Minimum angle", "Angle minimum", "Ângulo mínimo", "Minimaler Winkel" },
                { "Angulo maximo", "Maximum angle", "Angle maximum", "Ângulo máximo", "Maximaler Winkel" },
                { "FPS objetivo", "Target FPS", "FPS cible", "FPS alvo", "Ziel-FPS" },
                { "Limitar en pantallas de carga", "Limit on loading screens", "Limiter sur les écrans de chargement", "Limitar nas telas de carregamento", "Auf Ladebildschirmen begrenzen" },
                { "Limitar en menus", "Limit in menus", "Limiter dans les menus", "Limitar nos menus", "In Menüs begrenzen" },
                { "Metodo", "Method", "Méthode", "Método", "Methode" },
                { "Limite de compensacion (ms)", "Compensation limit (ms)", "Limite de compensation (ms)", "Limite de compensação (ms)", "Ausgleichslimit (ms)" },
                { "Temporizador de alta resolucion", "High-resolution timer", "Minuterie haute résolution", "Temporizador de alta resolução", "Hochauflösender Timer" },
                { "Cargar archivos mientras espera", "Load files while waiting", "Charger des fichiers en attendant", "Carregar arquivos enquanto espera", "Dateien während des Wartens laden" },
                { "Cuenta por segundo", "Count per second", "Comptage par seconde", "Contagem por segundo", "Zählung pro Sekunde" },
                { "Intervalo promedio", "Average interval", "Intervalle moyen", "Intervalo médio", "Durchschnittsintervall" },
                { "Tiempo RMS", "RMS time", "Temps RMS", "Tempo RMS", "RMS-Zeit" },
                { "Intervalo de actualizacion", "Update interval", "Intervalle de mise à jour", "Intervalo de atualização", "Aktualisierungsintervall" },
                { "Decimales", "Decimals", "Décimales", "Casas decimais", "Dezimalstellen" },
                { "Posicion", "Position", "Position", "Posição", "Position" },
                { "Arriba izquierda", "Top left", "En haut à gauche", "Superior esquerdo", "Oben links" },
                { "Arriba derecha", "Top right", "En haut à droite", "Superior direito", "Oben rechts" },
                { "Abajo izquierda", "Bottom left", "En bas à gauche", "Inferior esquerdo", "Unten links" },
                { "Abajo derecha", "Bottom right", "En bas à droite", "Inferior direito", "Unten rechts" },
                { "Fondo", "Background", "Arrière-plan", "Fundo", "Hintergrund" },
                { "Ninguno", "None", "Aucun", "Nenhum", "Keine" },
                { "Sombra", "Shadow", "Ombre", "Sombra", "Schatten" },
                { "Rectangulo", "Rectangle", "Rectangle", "Retângulo", "Rechteck" },
                { "Color de texto", "Text color", "Couleur du texte", "Cor do texto", "Textfarbe" },
                { "Blanco", "White", "Blanc", "Branco", "Weiß" },
                { "Negro", "Black", "Noir", "Preto", "Schwarz" },
                { "Amarillo", "Yellow", "Jaune", "Amarelo", "Gelb" },
                { "Cian", "Cyan", "Cyan", "Ciano", "Cyan" },
                { "Verde", "Green", "Vert", "Verde", "Grün" },
                { "Rojo", "Red", "Rouge", "Vermelho", "Rot" },
                { "Color de fondo", "Background color", "Couleur de l'arrière-plan", "Cor do fundo", "Hintergrundfarbe" },
                { "Gris", "Gray", "Gris", "Cinza", "Grau" },
                { "Azul", "Blue", "Bleu", "Azul", "Blau" },
                { "Opacidad de fondo", "Background opacity", "Opacité de l'arrière-plan", "Opacidade do fundo", "Hintergrunddeckkraft" },
                { "Proporcion automatica", "Automatic aspect ratio", "Format automatique", "Proporção automática", "Automatisches Seitenverhältnis" },
                { "Proporcion de aspecto", "Aspect ratio", "Format d'image", "Proporção de aspecto", "Seitenverhältnis" },
                { "Posicion del radar", "Radar position", "Position du radar", "Posição do radar", "Radarposition" },
                { "Mundo", "World", "Monde", "Mundo", "Welt" },
                { "Modo de FOV", "FOV mode", "Mode FOV", "Modo de FOV", "FOV-Modus" },
                { "Bloquear horizontal", "Lock horizontal", "Bloquer l'horizontale", "Travar horizontal", "Horizontal sperren" },
                { "Bloquear vertical", "Lock vertical", "Bloquer la verticale", "Travar vertical", "Vertikal sperren" },
                { "Ajustar", "Fit", "Ajuster", "Ajustar", "Anpassen" },
                { "Zoom", "Zoom", "Zoom", "Zoom", "Zoom" },
                { "Promedio", "Average", "Moyenne", "Média", "Durchschnitt" },
                { "FOV", "FOV", "FOV", "FOV", "FOV" },
                { "Bonus Game", "Bonus Game", "Mode bonus", "Modo bônus", "Bonusspiel" },
                { "HUD", "HUD", "HUD", "HUD", "HUD" },
                { "Menus", "Menus", "Menus", "Menus", "Menüs" },
                { "Cursor", "Cursor", "Curseur", "Cursor", "Cursor" },
                { "Peliculas", "Movies", "Films", "Filmes", "Filme" },
                { "Color de bandas de pelicula", "Movie letterbox color", "Couleur des bandes du film", "Cor das barras do filme", "Farbe der Film-Balken" },
                { "Color de las bandas", "Letterbox color", "Couleur des bandes", "Cor das barras", "Balkenfarbe" },
                { "Camaras de inicio de mision", "Mission start cameras", "Caméras de début de mission", "Câmeras de início de missão", "Missionsstart-Kameras" },
                { "Camaras de carrera callejera", "Street race cameras", "Caméras de course de rue", "Câmeras de corrida de rua", "Straßenrennen-Kameras" },
                { "Camara de bonus game", "Bonus game camera", "Caméra du mode bonus", "Câmera do modo bônus", "Bonusspiel-Kamera" },
                { "Iniciar Super Sprint", "Start Super Sprint", "Démarrer Super Sprint", "Iniciar Super Sprint", "Super Sprint starten" },
                { "Nivel", "Level", "Niveau", "Nível", "Level" },
                { "Nivel 1", "Level 1", "Niveau 1", "Nível 1", "Level 1" },
                { "Nivel 2", "Level 2", "Niveau 2", "Nível 2", "Level 2" },
                { "Nivel 3", "Level 3", "Niveau 3", "Nível 3", "Level 3" },
                { "Nivel 4", "Level 4", "Niveau 4", "Nível 4", "Level 4" },
                { "Nivel 5", "Level 5", "Niveau 5", "Nível 5", "Level 5" },
                { "Nivel 6", "Level 6", "Niveau 6", "Nível 6", "Level 6" },
                { "Nivel 7", "Level 7", "Niveau 7", "Nível 7", "Level 7" },
                { "Mision", "Mission", "Mission", "Missão", "Mission" },
                { "Mision 1", "Mission 1", "Mission 1", "Missão 1", "Mission 1" },
                { "Mision 2", "Mission 2", "Mission 2", "Missão 2", "Mission 2" },
                { "Mision 3", "Mission 3", "Mission 3", "Missão 3", "Mission 3" },
                { "Mision 4", "Mission 4", "Mission 4", "Missão 4", "Mission 4" },
                { "Mision 5", "Mission 5", "Mission 5", "Missão 5", "Mission 5" },
                { "Mision 6", "Mission 6", "Mission 6", "Missão 6", "Mission 6" },
                { "Mision 7", "Mission 7", "Mission 7", "Missão 7", "Mission 7" },
                { "Mision 8", "Mission 8", "Mission 8", "Missão 8", "Mission 8" },
                { "Mision 9", "Mission 9", "Mission 9", "Missão 9", "Mission 9" },
                { "Mision 10", "Mission 10", "Mission 10", "Missão 10", "Mission 10" },
                { "Muestras MSAA", "MSAA samples", "Échantillons MSAA", "Amostras MSAA", "MSAA-Proben" },
                { "Monedas iniciales", "Starting coins", "Pièces de départ", "Moedas iniciais", "Startmünzen" },
                { "Congelar temporizador de mision", "Freeze mission timer", "Geler le minuteur de mission", "Congelar o cronômetro da missão", "Missionszeit einfrieren" },
                { "Congelar objetivos de tiempo", "Freeze timed objectives", "Geler les objectifs chronométrés", "Congelar objetivos de tempo", "Zeitziele einfrieren" },
                { "Permitir voltear coches de IA", "Allow AI cars to flip", "Autoriser le retournement des voitures IA", "Permitir capotar carros de IA", "KI-Fahrzeuge überschlagen lassen" },
                { "Coches del jugador", "Player cars", "Voitures du joueur", "Carros do jogador", "Spielerfahrzeuge" },
                { "Coches IA en persecucion", "Chasing AI cars", "Voitures IA en poursuite", "Carros de IA perseguindo", "Verfolgende KI-Fahrzeuge" },
                { "Coches IA en carrera", "Racing AI cars", "Voitures IA en course", "Carros de IA em corrida", "Rennende KI-Fahrzeuge" },
                { "Coches IA evasivos", "Evasive AI cars", "Voitures IA évasives", "Carros de IA evasivos", "Ausweichende KI-Fahrzeuge" },
                { "Coches IA objetivo", "Target AI cars", "Voitures IA cibles", "Carros de IA alvo", "Ziel-KI-Fahrzeuge" },
                { "Coches libres/trafico", "Free/traffic cars", "Voitures libres/circulation", "Carros livres/trânsito", "Freie Fahrzeuge/Verkehr" },
                { "Vallas", "Fences", "Barrières", "Cercas", "Zäune" },
                { "Fisica estatica", "Static physics", "Physique statique", "Física estática", "Statische Physik" },
                { "Fisica dinamica", "Dynamic physics", "Physique dynamique", "Física dinâmica", "Dynamische Physik" },
                { "Personajes no jugadores", "Non-player characters", "Personnages non-joueurs", "Personagens não jogadores", "Nicht-Spieler-Charaktere" },
                { "Otros personajes jugadores", "Other player characters", "Autres personnages joueurs", "Outros personagens jogadores", "Weitere Spielercharaktere" },
                { "Suelo/intersectores", "Ground/intersectors", "Sol/intersecteurs", "Chão/intersetores", "Boden/Intersektoren" },
                { "Elige el idioma de la interfaz del Mod Loader.", "Choose the Mod Loader interface language.", "Choisis la langue de l'interface du Mod Loader.", "Escolha o idioma da interface do Mod Loader.", "Wähle die Sprache der Mod-Loader-Oberfläche." },
            };
            const std::size_t kTranslationCount =
                sizeof( kTranslations ) / sizeof( kTranslations[ 0 ] );

            std::string LowerTrim( const std::string& value )
            {
                std::size_t begin = 0;
                while( begin < value.size() &&
                       ( value[ begin ] == ' ' || value[ begin ] == '\t' ||
                         value[ begin ] == '\r' || value[ begin ] == '\n' ) )
                {
                    ++begin;
                }
                std::size_t end = value.size();
                while( end > begin &&
                       ( value[ end - 1 ] == ' ' || value[ end - 1 ] == '\t' ||
                         value[ end - 1 ] == '\r' || value[ end - 1 ] == '\n' ) )
                {
                    --end;
                }
                std::string result = value.substr( begin, end - begin );
                for( std::size_t i = 0; i < result.size(); ++i )
                {
                    if( result[ i ] >= 'A' && result[ i ] <= 'Z' )
                    {
                        result[ i ] = static_cast< char >( result[ i ] - 'A' + 'a' );
                    }
                }
                return result;
            }
        }

        Language GetLanguage()
        {
            return static_cast< Language >( sLanguage.load() );
        }

        void SetLanguage( Language language )
        {
            const int value = static_cast< int >( language );
            sLanguage.store( value >= static_cast< int >( Language::Spanish ) &&
                             value <= static_cast< int >( Language::German )
                                 ? value
                                 : static_cast< int >( Language::Spanish ) );
        }

        const char* Pick( const char* es, const char* en, const char* fr,
                          const char* pt, const char* de )
        {
            switch( GetLanguage() )
            {
            case Language::English: return en;
            case Language::French: return fr;
            case Language::PortugueseBrazil: return pt;
            case Language::German: return de;
            case Language::Spanish:
            default: return es;
            }
        }

        const char* FromSpanish( const char* spanishText )
        {
            if( spanishText == NULL )
            {
                return "";
            }
            for( std::size_t i = 0; i < kTranslationCount; ++i )
            {
                const TranslationEntry& entry = kTranslations[ i ];
                if( std::strcmp( entry.es, spanishText ) == 0 )
                {
                    return Pick( entry.es, entry.en, entry.fr, entry.pt, entry.de );
                }
            }
            return spanishText;
        }

        bool ParseLanguage( const std::string& raw, Language& language )
        {
            const std::string value = LowerTrim( raw );
            if( value == "es" || value == "sp" || value == "spanish" )
            {
                language = Language::Spanish;
                return true;
            }
            if( value == "en" || value == "english" )
            {
                language = Language::English;
                return true;
            }
            if( value == "fr" || value == "french" || value == "francais" )
            {
                language = Language::French;
                return true;
            }
            if( value == "pt" || value == "pt-br" || value == "pt_br" ||
                value == "portuguese" || value == "portugues" )
            {
                language = Language::PortugueseBrazil;
                return true;
            }
            if( value == "de" || value == "german" || value == "deutsch" )
            {
                language = Language::German;
                return true;
            }
            return false;
        }

        const char* LanguageCode( Language language )
        {
            switch( language )
            {
            case Language::English: return "en";
            case Language::French: return "fr";
            case Language::PortugueseBrazil: return "pt";
            case Language::German: return "de";
            case Language::Spanish:
            default: return "es";
            }
        }

        const char* LanguageDisplayName( Language language )
        {
            switch( language )
            {
            case Language::English: return "English";
            case Language::French: return "Français";
            case Language::PortugueseBrazil: return "Português (Brasil)";
            case Language::German: return "Deutsch";
            case Language::Spanish:
            default: return "Español";
            }
        }

        Language NextLanguage( Language language )
        {
            switch( language )
            {
            case Language::Spanish: return Language::English;
            case Language::English: return Language::French;
            case Language::French: return Language::PortugueseBrazil;
            case Language::PortugueseBrazil: return Language::German;
            case Language::German:
            default: return Language::Spanish;
            }
        }
    }
}
