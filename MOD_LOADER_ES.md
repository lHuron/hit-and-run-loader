# 🧩 Hit & Run Loader — Guía del Mod Loader en español

Este repositorio reúne el port Android de **The Simpsons: Hit & Run** y su
**Mobile Mod Loader**, una interfaz y capa de compatibilidad pensada para
cargar mods de la comunidad sin modificar los archivos originales del juego.

La idea es que puedas instalar, activar, configurar y diagnosticar mods desde
el propio juego, con soporte para hacks integrados, archivos de configuración
propios y contenido personalizado.

> La interfaz del Mod Loader se puede usar en español, inglés, francés,
> portugués de Brasil y alemán. El idioma del juego se mantiene independiente.

---

## 🚀 Qué se puede hacer en el Mod Loader

### 1. Gestionar mods instalados

Desde la pestaña **Mods**:

- Escanear la carpeta de mods y detectar archivos `.lmlm` (archivos LSPA).
- Ver cada mod como una tarjeta con su nombre, autor, versión, descripción y
  archivo correspondiente.
- Distinguir mods válidos e inválidos: si un archivo está dañado o le falta
  `Meta.ini`, aparece como error con su motivo.
- Filtrar entre **Todos** y **Habilitados**.
- Ordenar la lista por **Nombre**, **Autor** o **Archivo**.
- Refrescar el escaneo para detectar mods nuevos o cambios sin cerrar la app.
- Activar o desactivar mods válidos con el interruptor de cada tarjeta. El
  estado queda guardado en `ModLoader.ini`.
- Abrir los ajustes propios de cada mod con el botón de tuerca cuando el mod
  define opciones en su `Meta.ini`.
- Consultar el botón de dependencias/diagnóstico de cada mod (se muestra si
  activás esa opción en **Ajustes**).

### 2. Configurar ajustes por mod

Los mods pueden definir ajustes propios en su `Meta.ini`:

- Casillas de activar/desactivar.
- Listas de opciones (se recorren con `<  opción  >`).
- Campos numéricos editables.
- Textos informativos o etiquetas.

Los valores elegidos se guardan por mod en `ModSettings.ini`, separados de
`ModLoader.ini`, y se conservan entre partidas. Si un mod no tiene ajustes
disponibles, el modal lo indica en lugar de mostrar una lista vacía.

### 3. Usar y configurar los hacks integrados del launcher

La pestaña **Hacks** reúne los hacks integrados del Mod Loader, agrupados por
categoría:

- **Cheats Mods**: No Cheats, No Jump Limit, No Time Limits, Unlock All
  Missions, Unlock All Outfits, Unlock All Vehicles, Unlock Bonus Game.
- **Gameplay**: Cancellable Initial Walk, No Audio, On Foot Orbit Camera,
  Invert Camera Controls, Free Camera, Drunk Camera, No Automatic Saved Game
  Load, No Saved Games, Per Level Coin Count, Replayable Bonus Missions,
  Skip Main Menu, Starting Coins.
- **Bugs Fixes**: Bug Fixes y Restore Wasp Destroy Dialog.
- **Graphics**: Antialiasing, Hover Car Refraction, Sphere Map Reflections,
  Frame Limiter, Frame Rate Counter, Aspect Ratio Support, Letterbox.
- **Interior Mods**: Interior Jumping, Interior Kicking, Interior Sprinting.
- **Movies**: No Introduction Movies, Skippable FMVs, Skippable Start Cameras.
- **Vehicles**: Flippable Cars, No Explosion Exit Delay, No Fast Car Reset,
  One Tap Player Car Death.
- **World**: No Coins, No Gags, No Hit & Run Music, No Hit & Run,
  No Pedestrians, No Suppressed Drivers, No Traffic, No Wrenches.

Cada tarjeta muestra su estado (habilitado, deshabilitado, no disponible o no
aplica), si fue activado por algún mod y, cuando corresponde, qué mods lo
requieren o lo piden como opcional.

Los hacks integrados que lo permiten se pueden activar/desactivar desde la
misma pestaña. Muchos también tienen opciones configurables desde el botón de
tuerca, por ejemplo:

- **On Foot Orbit Camera**: sensibilidad, mantener rotación/objetivo, suavizado
  de zoom, cámara en el aire, opciones para gamepad, etc.
- **Free Camera**: velocidades de movimiento/giro/zoom y rotación invertida.
- **Drunk Camera**: ángulos mínimo y máximo de balanceo.
- **Frame Limiter**: FPS objetivo, límite en pantallas de carga/menús, método
  de espera, compensación, temporizador de alta resolución y carga de archivos.
- **Frame Rate Counter**: método de conteo, intervalo, decimales, posición,
  fondo, colores y opacidad.
- **Aspect Ratio Support**: proporción automática o manual (incluye `20:9`),
  posición del radar (`HUDMapPosition`), FOV, HUD, menús, cursor, películas y
  color de bandas.
- **Letterbox**: proporción de aspecto y color de las bandas.
- **Skippable Start Cameras**: cámaras de inicio de misión, carrera callejera
  y modo bonus.
- **Skip Main Menu**: Super Sprint, nivel y misión de inicio.
- **Antialiasing**: cantidad de muestras MSAA compatible con la GPU.
- **Starting Coins**: monedas iniciales.
- **No Time Limits**: congelar temporizador de misión y objetivos de tiempo.
- **Flippable Cars**: permitir que los coches de IA se den vuelta en el aire.
- **One Tap Player Car Death**: qué tipos de objeto destruyen el coche del
  jugador de un solo golpe.

Las opciones se almacenan en `ModLoader.ini`, bajo `[HackOptions]` con el
formato `Option.<HackId>.<Clave>=<Valor>`.

### 4. Revisar compatibilidad y diagnosticar problemas

El Mod Loader analiza las declaraciones de los mods y el estado real del
sistema de archivos virtual (VFS):

- Dependencias entre mods: requeridas y opcionales.
- Dependencias de hacks: requeridas y opcionales.
- Conflictos declarados entre mods o con hacks.
- Referencias faltantes, ambiguas, deshabilitadas o incompatibles.
- Ciclos de dependencias entre mods o hacks.
- Problemas de consistencia: mods habilitados que no llegaron al snapshot,
  contenido sin mod habilitado, identidades duplicadas.
- Colisiones en el VFS: varios mods aportando la misma ruta, quién gana por
  prioridad y qué participantes existen.
- Fusiones de scripts de recompensa y de claves de configuración.
- Hallazgos de contenido: rutas duplicadas, archivos ilegibles, tamaños
  excedidos, rutas inseguras, redirecciones/handlers inválidos, contenido
  bloqueado, etc.

Hay dos vistas de informe:

- **Informe de compatibilidad global**: resumen por secciones (consistencia,
  dependencias/hacks/conflictos, colisiones/participantes y hallazgos de
  contenido) con badges de estado.
- **Diagnóstico por mod**: se abre desde la tarjeta del mod y muestra las
  incidencias que afectan a ese mod con su detalle.

Los avisos y diagnósticos se actualizan en vivo al cambiar el idioma de la
interfaz, sin necesidad de reconstruir el snapshot VFS.

### 5. Instalar contenido y mods con archivos virtuales

El Mod Loader monta el contenido de los mods en un **VFS** (sistema de archivos
virtual) sin reemplazar los archivos originales del juego en disco:

- **CustomFiles/** y **AdditionalFiles/** para superponer o añadir archivos del
  juego (modelos, texturas, personajes, misiones, etc.).
- **CustomText/** y `CustomText.ini` para reemplazar textos del juego, con
  soporte para los INI UTF-16 de los mods y resolución por idioma/contexto.
- **CustomFiles.ini** y **CustomFiles.lua** para inicialización y handlers del
  mod.
- **Resources/** y archivos del espacio privado del mod (`Meta.ini`,
  `CustomFiles.*`, `Resources/`) que no compiten en el VFS compartido.
- **Scripts de recompensa**: el compositor combinado fusiona scripts de varios
  mods en un archivo generado y manda ese resultado al juego.
- **Configuraciones de hacks**: algunos archivos raíz se fusionan por sección y
  clave; otros usan prioridad o reemplazo directo según el contrato.
- **ForeOverride / ForceOverride** para prioridades especiales entre mods.
- Posibilidad de ignorar conflictos (`IgnoreConflicts`) en mods que lo
  declaren.

Todo el contenido montado se valida antes de publicarse: se rechazan rutas que
escapen del archivo, duplicados, redirecciones/handlers peligrosos, archivos
demasiado grandes o ilegibles y rutas inseguras.

### 6. Ejecutar mods con Lua y APIs de contenido

El Mod Loader incorpora **Lua 5.3.5** para mods que usan `CustomFiles.lua`:

- Inicialización del mod y registro de `PathHandlers`.
- Lectura/consulta de archivos base del juego (`ReadFile`, `Exists`, etc.).
- Acceso a ajustes propios del mod (`GetSetting` y API de configuración).
- Consulta del idioma del juego actual (`GetGameLanguage`).
- Resolución de rutas del mod por nombre interno y alias `/Mods`.
- Redirecciones de archivos y hooks de juego.

Además hay soporte/adaptaciones para muchos tipos de mods de la comunidad,
entre ellos:

- Contenido y tiendas personalizadas: `CustomShopSupport`,
  `3DPhoneBoothPreviewSupport`, `CustomCarSupport`, `IncreasedRewardLimits`.
- Misiones y objetos: `CustomBonusMissionSupport`, `CustomLimits`,
  `CustomTriggerActions`, `AdditionalScriptFunctionality`,
  `CustomRewardQuestSupport`, `NoBonusGame`.
- Mundo y tráfico: `CustomRoadBehaviour`, `RoadNames`, `CustomTrafficSupport`,
  `CustomInteriorSupport`, `WalkerCameraDataSupport`,
  `NoMainMenuCameraAnimations`, `HUDMapIgnorePlayerHeight`.
- Audio e imagen: `CustomAudioSupport`, `OggVorbisSupport`,
  `VideoTextureSupport`, `OverrideShaderParameters`,
  `IncreasedVideoResolutionSupport`, `CustomVertexShaderSupport`,
  `RefractionShaderSupport`.
- Personajes, guardado y UI: `CustomCharacterSupport`,
  `CustomDialogueCharacterCodes`, `CustomSaveData`, `CustomModSaveData`,
  `CustomMainMenuItems`, `CustomMissionSkipFailCounts`,
  `CustomSkinPreviewAnimations`, `CustomAnimationSetSupport`,
  `CustomStatsTotals`, `CustomLicenseScreenTime`.

> Algunas integraciones son parciales o experimentales según el hack/motor
> Android. La interfaz de compatibilidad y los diagnósticos muestran qué mods
> están completos, parciales o limitados.

### 7. Personalizar la interfaz del Mod Loader

En la pestaña **Ajustes**:

- **Panel lateral compacto**: mostrar solo iconos para dar más espacio a la
  lista.
- **Botón de dependencias**: mostrar en cada mod el botón de dependencias,
  hacks y conflictos.
- Ver la carpeta de mods activa, el archivo de preferencias
  (`ModLoader.ini`) y el archivo de ajustes por mod (`ModSettings.ini`).
- Elegir el **Idioma** de la interfaz del Mod Loader: Español, English,
  Français, Português (Brasil) o Deutsch. El cambio se aplica en vivo y se
  guarda en `ModLoader.ini` (`[Interface] Language=es|en|fr|pt|de`).

También hay una sección **Acerca de** con versión, autor, juego, créditos y
licencias.

### 8. Persistencia y archivos importantes

Según el modo de almacenamiento elegido en Android:

- Almacenamiento propio de la app:
  `/storage/emulated/0/Android/data/com.c4rlox.simpsons/files`
- Almacenamiento compartido:
  `/storage/emulated/0/c4rloxSimpsons`

Dentro de la raíz activa:

- `mods/` (o `Mods/`): carpeta donde se colocan los `.lmlm`.
- `ModLoader.ini`: preferencias del Mod Loader, estado de mods, orden de carga,
  hacks integrados (`[Hacks]`) y opciones de hacks (`[HackOptions]`).
- `ModSettings.ini`: valores de los ajustes por mod.

Además, el APK incluye algunos mods que se copian automáticamente a `mods/`
si faltan en el primer arranque, como `Speedometer.lmlm` y
`HUD Tweaks.lmlm`.

### 9. Seguridad y protección de mods

- Se validan rutas y contenidos antes de montar nada.
- Se aplican límites de tamaño y cantidad para textos personalizados, archivos
  de hacks y scripts de recompensa.
- Se detectan y reportan rutas duplicadas, redirecciones o handlers inseguros y
  contenido bloqueado.
- Los mods marcados como protegidos no se montan ni se modifican.
- El Mod Loader no altera los archivos originales del juego: los cambios viven
  en el VFS y en archivos de configuración/guardado separados.

---

## 📚 Documentación relacionada

- [Cómo instalar](INSTALLATION.md)
- [Controles táctiles](TOUCH_CONTROLS.md)
- [Controles del mando](CONTROLLER_CONTROLS.md)
- [Características del port](FEATURES.md)
- [Problemas conocidos](KNOWN_ISSUES.md)
- [Novedades](CHANGELOG.md)
- [Trabajo futuro](FUTURE_WORK.md)

---

## ℹ️ Nota

Esta documentación describe las capacidades del Mod Loader incluido en este
repositorio. El proyecto sigue en desarrollo: algunas funciones pueden variar
entre versiones y ciertos hacks o tipos de mod pueden tener soporte parcial.
