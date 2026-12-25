#ifndef MOBILE_MOD_LOADER_MOD_HACK_IDS_H
#define MOBILE_MOD_LOADER_MOD_HACK_IDS_H

//=============================================================================
// Canonical hack IDs shared by Mobile Mod Loader and the engine call sites.
//
// This header is intentionally self-contained: it only declares string
// constants and must not include game, RAD, SDL or loader headers. Engine
// translation units that use these constants include it explicitly instead of
// pulling it into ModHackManager.h.
//
// IDs are matched case-insensitively. The values retain the engine/launcher
// spelling for readability; HackRegistry lowercases them internally.
//=============================================================================

namespace ModHackIds
{
    // Launcher built-in hacks (shown in the Hacks tab).
    const char* const NoCheats = "NoCheats";
    const char* const NoJumpLimit = "NoJumpLimit";
    const char* const NoTimeLimits = "NoTimeLimits";
    const char* const UnlockAllMissions = "UnlockAllMissions";
    const char* const UnlockAllOutfits = "UnlockAllOutfits";
    const char* const UnlockAllVehicles = "UnlockAllVehicles";
    const char* const UnlockBonusGame = "UnlockBonusGame";
    const char* const CancellableInitialWalk = "CancellableInitialWalk";
    const char* const NoAudio = "NoAudio";
    const char* const OrbitCamera = "OrbitCamera";
    const char* const InvertCameraControls = "InvertCameraControls";
    const char* const FreeCamera = "FreeCamera";
    const char* const DrunkCamera = "DrunkCamera";
    const char* const NoAutomaticSavedGameLoad = "NoAutomaticSavedGameLoad";
    const char* const NoSavedGames = "NoSavedGames";
    const char* const PerLevelCoinCount = "PerLevelCoinCount";
    const char* const ReplayableBonusMissions = "ReplayableBonusMissions";
    const char* const SkipMainMenu = "SkipMainMenu";
    const char* const StartingCoins = "StartingCoins";
    const char* const BugFixes = "BugFixes";
    const char* const RestoreWaspDestroyDialog = "RestoreWaspDestroyDialog";
    const char* const Antialiasing = "Antialiasing";
    const char* const HoverCarRefraction = "HoverCarRefraction";
    const char* const LensFlare = "LensFlare";
    const char* const SphereMaps = "SphereMaps";
    const char* const FrameLimiter = "FrameLimiter";
    const char* const FrameRateCounter = "FrameRateCounter";
    const char* const AspectRatioSupport = "AspectRatioSupport";
    const char* const Letterbox = "Letterbox";
    const char* const InteriorJumping = "InteriorJumping";
    const char* const InteriorKicking = "InteriorKicking";
    const char* const InteriorSprinting = "InteriorSprinting";
    const char* const NoIntroductionMovies = "NoIntroductionMovies";
    const char* const SkippableFMVs = "SkippableFMVs";
    const char* const SkippableStartCameras = "SkippableStartCameras";
    const char* const FlippableCars = "FlippableCars";
    const char* const NoExplosionExitDelay = "NoExplosionExitDelay";
    const char* const NoFastCarReset = "NoFastCarReset";
    const char* const OneTapPlayerCarDeath = "OneTapPlayerCarDeath";
    const char* const NoCoins = "NoCoins";
    const char* const NoGags = "NoGags";
    const char* const NoHitAndRunMusic = "NoHitAndRunMusic";
    const char* const NoHitAndRun = "NoHitAndRun";
    const char* const NoPedestrians = "NoPedestrians";
    const char* const NoSuppressedDrivers = "NoSuppressedDrivers";
    const char* const NoTraffic = "NoTraffic";
    const char* const NoWrenches = "NoWrenches";

    // Capability/hack entries consumed by engine or loader hooks but not
    // shown as selectable built-ins in the Hacks tab.
    const char* const AdditionalScriptFunctionality = "AdditionalScriptFunctionality";
    const char* const DynamicTreeNodeEntityLimits = "DynamicTreeNodeEntityLimits";
    const char* const FileSystemRCFs = "FileSystemRCFs";
    const char* const IncreasedRewardLimits = "IncreasedRewardLimits";
    const char* const CustomCharacterSupport = "CustomCharacterSupport";
    const char* const OverrideShaderParameters = "OverrideShaderParameters";
    const char* const VideoTextureSupport = "VideoTextureSupport";
    const char* const OggVorbisSupport = "OggVorbisSupport";
    const char* const CustomSaveData = "CustomSaveData";
    const char* const CustomModSaveData = "CustomModSaveData";
    const char* const CustomMainMenuItems = "CustomMainMenuItems";
    const char* const CustomMissionSkipFailCounts = "CustomMissionSkipFailCounts";
    const char* const CustomSkinPreviewAnimations = "CustomSkinPreviewAnimations";
    const char* const CustomShopSupport = "CustomShopSupport";
    const char* const PhoneBoothPreviewSupport3D = "3DPhoneBoothPreviewSupport";
    const char* const IncreasedVideoResolutionSupport = "IncreasedVideoResolutionSupport";
    const char* const NoBonusGame = "NoBonusGame";
    const char* const CustomRewardQuestSupport = "CustomRewardQuestSupport";
    const char* const CustomAnimationSetSupport = "CustomAnimationSetSupport";
    const char* const WalkerCameraDataSupport = "WalkerCameraDataSupport";
    const char* const NoMainMenuCameraAnimations = "NoMainMenuCameraAnimations";
    const char* const HUDMapIgnorePlayerHeight = "HUDMapIgnorePlayerHeight";
    const char* const RefractionShaderSupport = "RefractionShaderSupport";
    const char* const CustomVertexShaderSupport = "CustomVertexShaderSupport";
}

namespace ModHackAliasIds
{
    // Persisted/legacy spellings that must keep resolving to their canonical ID.
    const char* const NoHitAndRuns = "nohitandruns";
    const char* const CustomVideoResolutionSupport = "CustomVideoResolutionSupport";
    const char* const CustomCarShopSupport = "CustomCarShopSupport";
    const char* const WalkerCameraDataBugFixTest = "WalkerCameraDataBugFixTest";
}

#endif // MOBILE_MOD_LOADER_MOD_HACK_IDS_H
