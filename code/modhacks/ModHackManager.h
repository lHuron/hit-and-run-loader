#ifndef MODHACKMANAGER_H
#define MODHACKMANAGER_H

//=============================================================================
// Mod Hack Manager
//
// Single entry point for the mod hack integrations. Every hack lives in its
// own unit under code/modhacks/hacks/ and only reads settings from enabled
// mods through the Mobile Mod Loader; when no mod requests a hack, the
// engine keeps its original behaviour.
//=============================================================================

#include <p3d/plat_types.hpp>
#include <p3d/p3dtypes.hpp>

#include <modhacks/hacks/CustomInteriorSupportHack.h>
#include <modhacks/hacks/CustomTriggerActionsHack.h>
#include <modhacks/hacks/CustomShopSupportHack.h>
#include <modhacks/hacks/AspectRatioSupportHack.h>

#include <string>

class tShader;
class tTexture;
class tEntityStore;

class ModHackManager
{
public:
    // Language file stem used by CustomText ("English", "French", ...).
    static void OnLanguageChanged( const char* language );

    // Text bible override. Returns NULL when no enabled mod overrides the
    // string ID.
    static P3D_UNICODE* GetTextOverride( const char* stringID );

    // Per-level light scales. Negative when not overridden.
    static float GetHeadlightScale( int levelIndex );
    static float GetTaillightScale( int levelIndex );

    // BugFixes.ini switches (false when no enabled mod sets the key).
    static bool IsBugFixEnabled( const char* key );

    // CustomRoadBehaviour.xml.
    static bool DisableTrafficGroundSnapping( int levelIndex,
                                              const char* roadName );
    static float GetUTurnTolerance( int levelIndex, const char* roadName,
                                    float defaultTolerance );

    // CustomDialogueCharacterCodes.ini.
    static tUID ResolveNongenericOutfitUID( tUID characterUID );
    static tUID GetDialogueCharacterUIDForCode( const char* code );
    static bool GetDialogueCharacterCodeForUID( tUID characterUID,
                                                std::string& code );

    // CustomStatsTotals.ini presence.
    static bool IsCustomStatsTotalsEnabled();

    // CustomBonusMissionSupport.ini street race character mission index.
    static bool GetStreetRaceIntroMissionIndex( tUID characterUID,
                                                int& missionIndex );

    // CustomCarSupport.ini skid-mark settings.
    static bool GetCarSkidSettings( const char* carName, bool& noSkid,
                                    bool& noFrontSkid,
                                    float& rearWidthMultiplier,
                                    float& frontWidthMultiplier );

    // CustomCarSupport.ini per-car settings.
    static bool GetCarIndexOverride( const char* carName, int& index );
    static bool GetCarHuskName( const char* carName, std::string& huskName );
    static bool IsNoHuskCar( const char* carName );
    static bool IsCustomHuskName( const char* carName );
    static bool IsCustomHuskIndex( int index );
    static bool CarHasRearWheelSparks( const char* carName );
    static bool IsCarBumperCamDisabled( const char* carName );

    struct ModHackFakeWheel
    {
        char joint[ 64 ];
        int copyRotation;
        int copySuspension[ 4 ];
        int numCopySuspension;
        int copySkidMarks;
        float steeringMultiplier;
    };
    static int GetCarFakeWheels( const char* carName,
                                 ModHackFakeWheel* out, int maxOut );

    // CustomLimits.ini (validated and clamped).
    static int GetCustomLimit( const char* section, const char* key,
                               int defaultValue, int minimum, int maximum );
    static float GetCustomLimitFloat( const char* section, const char* key,
                                      float defaultValue, float minimum,
                                      float maximum );
    static bool GetCustomOptionalLimit( const char* section, const char* key,
                                        int defaultValue, int minimum,
                                        int maximum, bool mergeMinimum,
                                        int& value, bool& useOriginalValue );

    // CustomTrafficSupport.xml.
    static int GetCustomTrafficAllocatedCars( int fallback );
    static int GetCustomTrafficMax( int fallback );
    static int GetCustomTrafficMaxOnFoot( int fallback );

    // CustomAudioSupport.xml.
    static int GetCustomMusicSamplingRate( int fallback );
    static int GetCustomInteriorMusicEventIndex( const char* interiorName,
                                                 int fallbackIndex );
    static int GetCustomStartAmbienceEventIndex( int levelNumber,
                                                 int missionIndex,
                                                 int fallbackEvent );

    // CustomInteriorSupport.ini.
    static int GetCustomInteriors( CustomInteriorSupportHack::Interior* out,
                                   int maxOut );

    // CustomTriggerActions.ini.
    static int GetCustomTriggerActions(
        CustomTriggerActionsHack::TriggerAction* out, int maxOut );

    // IncreasedRewardLimits.ini / [Previews] SkinLimit.
    static bool IsIncreasedRewardLimitsEnabled();
    static int GetPreviewSkinLimit( int fallback );

    // CustomCharacterSupport.ini per-character settings.
    static bool CharacterBlendModeSupport( const char* modelName );
    static bool CharacterIsLisa( const char* modelName, bool fallback );
    static bool CharacterIsMarge( const char* modelName, bool fallback );
    static int GetCharacterIdleWeights( const char* modelName, float* out,
                                        int maxOut );

    // OverrideShaderParameters.xml (called from P3D shader loading hooks).
    static void ApplyShaderParameterOverrides( tShader* shader );

    // VideoTextureSupport (.rmv referenced by P3D shader texture params).
    // CreateVideoTexture is the shader callback; animated textures advance
    // from Game::Run and are cleaned up through pure3d's texture destroyed
    // callback (installed by InstallEngineHooks).
    static tTexture* CreateVideoTexture( const char* textureName,
                                         tEntityStore* store );

    // RestoreWaspDestroyDialog optional hack and its INI option.
    static bool IsRestoreWaspDestroyDialogEnabled();
    static bool IsObjectDestroyDialogDisabled();

    // Registers the engine callbacks (P3D shader hooks and the Ogg Vorbis
    // file transformer). Idempotent; called during platform startup.
    static void InstallEngineHooks();

    // Hacks without a configuration file, enabled by RequiredHack.
    static bool IsDynamicTreeEntityLimitsEnabled();
    static bool IsAdditionalScriptFunctionalityEnabled();
    static bool IsFileSystemRcfsEnabled();

    // CustomMissionSkipFailCounts.ini.
    static int GetMissionSkipFailCount( int levelIndex, int missionIndex,
                                        int fallback );

    // CustomSkinPreviewAnimations.ini.
    static std::string GetSkinPreviewAnimationName( int levelIndex,
                                                    const char* fallback );

    // CustomShopSupport.xml / CustomCarShopSupport.ini.
    static bool GetCarShopConfig( int levelIndex, const char* jointName,
                                  std::string& character, bool& hasCharacter,
                                  std::string& conversation,
                                  bool& hasConversation );
    static bool GetSkinShopConfig(
        int levelIndex, const char* locatorName,
        CustomShopSupportHack::SkinShopConfig& out );
    static void SetActiveSkinShop( int levelIndex, const char* locatorName );
    static bool GetActiveSkinShopConfig(
        int levelIndex, CustomShopSupportHack::SkinShopConfig& out );
    static void ClearActiveSkinShop();
    static bool GetPhoneBoothConfig(
        int levelIndex, const char* locatorName,
        CustomShopSupportHack::PhoneBoothConfig& out );
    static void SetActivePhoneBooth( int levelIndex, const char* locatorName );
    static bool GetActivePhoneBoothConfig(
        int levelIndex, CustomShopSupportHack::PhoneBoothConfig& out );
    static void ClearActivePhoneBooth();
    static std::string GetSkinShopItemModelPath(
        const CustomShopSupportHack::ShopItem& item );
    static std::string GetPhoneBoothItemModelPath(
        const CustomShopSupportHack::ShopItem& item );

    // True when art\chars\<skinName>.cho and art\chars\<first6>_a.p3d exist
    // (in the base game or a mod), so selecting that skin must also use its
    // own animation set instead of the current player character's set.
    static bool HasCharacterAnimationSet( const char* skinName );

    // 3DPhoneBoothPreviewSupport.ini.
    static bool Is3DPhoneBoothPreviewEnabled();
    static std::string GetPhoneBoothPreviewBackgroundPath();
    static bool GetPhoneBoothPreviewFullScreen( bool fallback );
    static bool GetPhoneBoothPreviewDarkenLockedCars( bool fallback );
    static float GetPhoneBoothPreviewRadius( float fallback );

    // NoBonusGame.
    static bool IsNoBonusGameEnabled();

    // IncreasedVideoResolutionSupport / CustomVideoResolutionSupport.
    static bool IsIncreasedVideoResolutionSupportEnabled();

    // CustomAnimationSetSupport.
    static bool IsCustomAnimationSetSupportEnabled();

    // WalkerCameraDataSupport / WalkerCameraDataBugFixTest.
    static bool IsWalkerCameraDataSupportEnabled();

    // NoMainMenuCameraAnimations.
    static bool IsNoMainMenuCameraAnimationsEnabled();

    // AspectRatioSupport / Letterbox (opt-in built-in hacks).
    static bool IsAspectRatioSupportEnabled();
    static AspectRatioSupportSettings GetAspectRatioSupportSettings();
    static bool IsLetterboxEnabled();
    static LetterboxSettings GetLetterboxSettings();
    // Effective world camera aspect and rendered FOV for AspectRatioSupport.
    // Both keep the supplied baseline when the hack is not active.
    static float GetAspectRatioSupportAspect( float fallbackAspect );
    static float GetAspectRatioSupportWorldFov( float baseFov, float aspect );
    // FE/Hour layout helpers. isHud selects the HUD switch; otherwise Menus.
    static bool IsAspectRatioSupportFeEnabled( bool isHud );
    static bool GetAspectRatioSupportFeScale( bool isHud, float designAspect,
                                              float& scaleX, float& scaleY );
    // Render-scale correction for the 3D HUD coin (see AspectRatioSupportHack).
    static bool GetAspectRatioSupportHudCoinScale( float cameraAspect,
                                                   float& scaleX,
                                                   float& scaleY );
    // Cursor option icon scale factors from the active display/layout aspect.
    static bool GetAspectRatioSupportCursorScale( float& scaleX,
                                                 float& scaleY );
    // BonusGame switch (requires World).
    static bool IsAspectRatioSupportBonusGameEnabled();
    // Special camera shape exclusion (Iris/loading screen).
    static bool ShouldAdjustAspectRatioSupportCameraFov(
        const char* cameraName );
    // Letterbox hack viewport rectangle and bar colour.
    static bool GetAspectRatioSupportLetterboxLayout( int viewportWidth,
                                                      int viewportHeight,
                                                      int& x, int& y,
                                                      int& width, int& height,
                                                      unsigned int& colour );

    // Built-in launcher hacks (Hacks tab, ModLoader.ini [Hacks]/[HackOptions]).
    static bool IsBuiltinHackEnabled( const char* id, bool fallback = false );
    static bool GetBuiltinHackBoolOption( const char* id, const char* key,
                                          bool fallback );
    static int GetBuiltinHackIntOption( const char* id, const char* key,
                                        int fallback );
    static float GetBuiltinHackFloatOption( const char* id, const char* key,
                                            float fallback );

    // Applies command-line style built-in hack switches before engine
    // singletons are created (NoAudio, NoTraffic, NoPedestrians,
    // NoIntroductionMovies). Call from the platform after the mod UI and
    // mod CommandLine options have been applied.
    static void ApplyBuiltinBootOptions();
};

#endif // MODHACKMANAGER_H
