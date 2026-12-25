#include <modhacks/ModHackManager.h>
#include <ModHackIds.h>
#include <MobileModLoader.h>
#include <main/commandlineoptions.h>

#include <cstdlib>

#include <modhacks/hacks/BugFixesHack.h>
#include <modhacks/hacks/CustomBonusMissionSupportHack.h>
#include <modhacks/hacks/CustomCarSupportHack.h>
#include <modhacks/hacks/CustomDialogueCharacterCodesHack.h>
#include <modhacks/hacks/CustomHeadlightsHack.h>
#include <modhacks/hacks/CustomRoadBehaviourHack.h>
#include <modhacks/hacks/CustomStatsTotalsHack.h>
#include <modhacks/hacks/CustomTextHack.h>
#include <modhacks/hacks/CustomLimitsHack.h>
#include <modhacks/hacks/CustomTrafficSupportHack.h>
#include <modhacks/hacks/CustomAudioSupportHack.h>
#include <modhacks/hacks/CustomInteriorSupportHack.h>
#include <modhacks/hacks/CustomTriggerActionsHack.h>
#include <modhacks/hacks/IncreasedRewardLimitsHack.h>
#include <modhacks/hacks/CustomCharacterSupportHack.h>
#include <modhacks/hacks/OverrideShaderParametersHack.h>
#include <modhacks/hacks/OggVorbisSupportHack.h>
#include <modhacks/hacks/VideoTextureSupportHack.h>
#include <modhacks/hacks/RestoreWaspDestroyDialogHack.h>
#include <modhacks/hacks/CustomMissionSkipFailCountsHack.h>
#include <modhacks/hacks/CustomSkinPreviewAnimationsHack.h>
#include <modhacks/hacks/CustomShopSupportHack.h>
#include <modhacks/hacks/3DPhoneBoothPreviewSupportHack.h>
#include <modhacks/hacks/NoBonusGameHack.h>
#include <modhacks/hacks/IncreasedVideoResolutionSupportHack.h>
#include <modhacks/hacks/CustomRewardQuestSupportHack.h>
#include <modhacks/hacks/CustomAnimationSetSupportHack.h>
#include <modhacks/hacks/WalkerCameraDataSupportHack.h>
#include <modhacks/hacks/NoMainMenuCameraAnimationsHack.h>
#include <modhacks/hacks/AspectRatioSupportHack.h>
#include <modhacks/LuaGameBridge.h>

#include <p3d/shader.hpp>
#include <p3d/utility.hpp>
#include <pddi/pddi.hpp>
#include <radmovie2.hpp>
#include <TextBible.h>

#include <atomic>
#include <map>
#include <mutex>
#include <string>

namespace
{
UnicodeChar* ScroobyTextOverride( const char* stringID )
{
    static_assert( sizeof( P3D_UNICODE ) == sizeof( UnicodeChar ),
                   "P3D_UNICODE and Scrooby UnicodeChar must have the same width" );
    return reinterpret_cast< UnicodeChar* >(
        ModHackManager::GetTextOverride( stringID ) );
}
}

void ModHackManager::OnLanguageChanged( const char* language )
{
    CustomTextHack::SetLanguage( language );
}

P3D_UNICODE* ModHackManager::GetTextOverride( const char* stringID )
{
    return CustomTextHack::GetOverride( stringID );
}

float ModHackManager::GetHeadlightScale( int levelIndex )
{
    return CustomHeadlightsHack::GetHeadlightScale( levelIndex );
}

float ModHackManager::GetTaillightScale( int levelIndex )
{
    return CustomHeadlightsHack::GetTaillightScale( levelIndex );
}

bool ModHackManager::IsBugFixEnabled( const char* key )
{
    return BugFixesHack::IsEnabled( key );
}

bool ModHackManager::DisableTrafficGroundSnapping( int levelIndex,
                                                   const char* roadName )
{
    return CustomRoadBehaviourHack::DisableTrafficGroundSnapping(
        levelIndex, roadName );
}

float ModHackManager::GetUTurnTolerance( int levelIndex, const char* roadName,
                                         float defaultTolerance )
{
    return CustomRoadBehaviourHack::GetUTurnTolerance( levelIndex, roadName,
                                                       defaultTolerance );
}

tUID ModHackManager::ResolveNongenericOutfitUID( tUID characterUID )
{
    return CustomDialogueCharacterCodesHack::ResolveNongenericOutfit(
        characterUID );
}

tUID ModHackManager::GetDialogueCharacterUIDForCode( const char* code )
{
    return CustomDialogueCharacterCodesHack::GetCharacterUIDForCode( code );
}

bool ModHackManager::GetDialogueCharacterCodeForUID( tUID characterUID,
                                                     std::string& code )
{
    return CustomDialogueCharacterCodesHack::GetCharacterCodeForUID(
        characterUID, code );
}

bool ModHackManager::IsCustomStatsTotalsEnabled()
{
    return CustomStatsTotalsHack::IsEnabled();
}

bool ModHackManager::GetStreetRaceIntroMissionIndex( tUID characterUID,
                                                     int& missionIndex )
{
    return CustomBonusMissionSupportHack::GetStreetRaceIntroMissionIndex(
        characterUID, missionIndex );
}

bool ModHackManager::GetCarSkidSettings( const char* carName, bool& noSkid,
                                         bool& noFrontSkid,
                                         float& rearWidthMultiplier,
                                         float& frontWidthMultiplier )
{
    return CustomCarSupportHack::GetSkidSettings(
        carName, noSkid, noFrontSkid, rearWidthMultiplier,
        frontWidthMultiplier );
}

bool ModHackManager::GetCarIndexOverride( const char* carName, int& index )
{
    return CustomCarSupportHack::GetIndex( carName, index );
}

bool ModHackManager::GetCarHuskName( const char* carName,
                                     std::string& huskName )
{
    return CustomCarSupportHack::GetHuskName( carName, huskName );
}

bool ModHackManager::IsNoHuskCar( const char* carName )
{
    return CustomCarSupportHack::IsNoHusk( carName );
}

bool ModHackManager::IsCustomHuskName( const char* carName )
{
    return CustomCarSupportHack::IsHuskName( carName );
}

bool ModHackManager::IsCustomHuskIndex( int index )
{
    return CustomCarSupportHack::IsHuskIndex( index );
}

bool ModHackManager::CarHasRearWheelSparks( const char* carName )
{
    return CustomCarSupportHack::HasRearWheelSparks( carName );
}

bool ModHackManager::IsCarBumperCamDisabled( const char* carName )
{
    return CustomCarSupportHack::IsNoBumperCam( carName );
}

int ModHackManager::GetCarFakeWheels( const char* carName,
                                      ModHackFakeWheel* out, int maxOut )
{
    if( out == NULL || maxOut <= 0 )
    {
        return 0;
    }
    CustomCarSupportHack::CarInfo info;
    if( !CustomCarSupportHack::GetCarInfo( carName, info ) )
    {
        return 0;
    }
    int count = 0;
    for( std::size_t i = 0;
         i < info.fakeWheels.size() && count < maxOut; ++i )
    {
        const CustomCarSupportHack::FakeWheel& src = info.fakeWheels[ i ];
        ModHackFakeWheel& dst = out[ count ];
        const std::size_t len = src.joint.size() < sizeof( dst.joint ) - 1
            ? src.joint.size() : sizeof( dst.joint ) - 1;
        for( std::size_t c = 0; c < len; ++c )
        {
            dst.joint[ c ] = src.joint[ c ];
        }
        dst.joint[ len ] = '\0';
        dst.copyRotation = src.copyRotation;
        dst.numCopySuspension = 0;
        for( std::size_t s = 0;
             s < src.copySuspension.size() && dst.numCopySuspension < 4; ++s )
        {
            dst.copySuspension[ dst.numCopySuspension++ ] = src.copySuspension[ s ];
        }
        dst.copySkidMarks = src.copySkidMarks;
        dst.steeringMultiplier = src.steeringMultiplier;
        ++count;
    }
    return count;
}

int ModHackManager::GetCustomLimit( const char* section, const char* key,
                                    int defaultValue, int minimum,
                                    int maximum )
{
    return CustomLimitsHack::GetLimit( section, key, defaultValue,
                                       minimum, maximum );
}

float ModHackManager::GetCustomLimitFloat( const char* section,
                                           const char* key,
                                           float defaultValue, float minimum,
                                           float maximum )
{
    return CustomLimitsHack::GetLimitFloat( section, key, defaultValue,
                                            minimum, maximum );
}

bool ModHackManager::GetCustomOptionalLimit( const char* section,
                                             const char* key,
                                             int defaultValue, int minimum,
                                             int maximum, bool mergeMinimum,
                                             int& value,
                                             bool& useOriginalValue )
{
    return CustomLimitsHack::GetOptionalLimit(
        section, key, defaultValue, minimum, maximum, mergeMinimum, value,
        useOriginalValue );
}

int ModHackManager::GetCustomTrafficAllocatedCars( int fallback )
{
    return CustomTrafficSupportHack::GetAllocatedCars( fallback );
}

int ModHackManager::GetCustomTrafficMax( int fallback )
{
    return CustomTrafficSupportHack::GetMaxTraffic( fallback );
}

int ModHackManager::GetCustomTrafficMaxOnFoot( int fallback )
{
    return CustomTrafficSupportHack::GetMaxTrafficOnFoot( fallback );
}

int ModHackManager::GetCustomMusicSamplingRate( int fallback )
{
    return CustomAudioSupportHack::GetMusicSamplingRate( fallback );
}

int ModHackManager::GetCustomInteriorMusicEventIndex(
    const char* interiorName, int fallbackIndex )
{
    return CustomAudioSupportHack::GetInteriorMusicEventIndex(
        interiorName, fallbackIndex );
}

int ModHackManager::GetCustomStartAmbienceEventIndex(
    int levelNumber, int missionIndex, int fallbackEvent )
{
    return CustomAudioSupportHack::GetStartAmbienceEventIndex(
        levelNumber, missionIndex, fallbackEvent );
}

int ModHackManager::GetCustomInteriors(
    CustomInteriorSupportHack::Interior* out, int maxOut )
{
    return CustomInteriorSupportHack::GetInteriors( out, maxOut );
}

int ModHackManager::GetCustomTriggerActions(
    CustomTriggerActionsHack::TriggerAction* out, int maxOut )
{
    return CustomTriggerActionsHack::GetTriggerActions( out, maxOut );
}

bool ModHackManager::IsIncreasedRewardLimitsEnabled()
{
    return IncreasedRewardLimitsHack::IsEnabled();
}

int ModHackManager::GetPreviewSkinLimit( int fallback )
{
    return IncreasedRewardLimitsHack::GetPreviewSkinLimit( fallback );
}

bool ModHackManager::CharacterBlendModeSupport( const char* modelName )
{
    return CustomCharacterSupportHack::GetBlendModeSupport( modelName );
}

bool ModHackManager::CharacterIsLisa( const char* modelName, bool fallback )
{
    return CustomCharacterSupportHack::GetIsLisa( modelName, fallback );
}

bool ModHackManager::CharacterIsMarge( const char* modelName, bool fallback )
{
    return CustomCharacterSupportHack::GetIsMarge( modelName, fallback );
}

int ModHackManager::GetCharacterIdleWeights( const char* modelName,
                                             float* out, int maxOut )
{
    return CustomCharacterSupportHack::GetIdleAnimationWeights(
        modelName, out, maxOut );
}

void ModHackManager::ApplyShaderParameterOverrides( tShader* shader )
{
    OverrideShaderParametersHack::Apply( shader );
}

tTexture* ModHackManager::CreateVideoTexture( const char* textureName,
                                              tEntityStore* store )
{
    return VideoTextureSupportHack::CreateVideoTexture( textureName, store );
}

bool ModHackManager::IsRestoreWaspDestroyDialogEnabled()
{
    return RestoreWaspDestroyDialogHack::IsEnabled();
}

bool ModHackManager::IsObjectDestroyDialogDisabled()
{
    return RestoreWaspDestroyDialogHack::IsObjectDestroyDialogDisabled();
}

namespace
{
    bool AspectRatioMovieRectCallback( unsigned int movieWidth,
                                       unsigned int movieHeight,
                                       int& posX, int& posY,
                                       float& multiplier,
                                       unsigned int& clearColour )
    {
        if( p3d::display == NULL ||
            !AspectRatioSupportHack::IsEnabled() )
        {
            return false;
        }
        const AspectRatioSupportSettings settings =
            AspectRatioSupportHack::GetSettings();
        const bool letterboxEnabled =
            AspectRatioSupportHack::IsLetterboxEnabled();
        if( !settings.movies && !letterboxEnabled )
        {
            return false;
        }
        const int viewportWidth = p3d::display->GetWidth();
        const int viewportHeight = p3d::display->GetHeight();
        if( viewportWidth <= 0 || viewportHeight <= 0 ||
            movieWidth == 0 || movieHeight == 0 )
        {
            return false;
        }
        const float automaticAspect =
            static_cast< float >( viewportWidth ) /
            static_cast< float >( viewportHeight );
        const LetterboxSettings letterbox =
            AspectRatioSupportHack::GetLetterboxSettings();
        const float targetAspect =
            AspectRatioSupportHack::ResolveLayoutAspect(
                settings, letterboxEnabled, letterbox, automaticAspect );
        const AspectRatioSupportHack::LetterboxRect area =
            AspectRatioSupportHack::ComputeAspectFitRect(
                viewportWidth, viewportHeight, targetAspect );
        if( area.width <= 0 || area.height <= 0 )
        {
            return false;
        }
        const float scaleX =
            static_cast< float >( area.width ) /
            static_cast< float >( movieWidth );
        const float scaleY =
            static_cast< float >( area.height ) /
            static_cast< float >( movieHeight );
        const float fit = scaleX < scaleY ? scaleX : scaleY;
        if( fit <= 0.0f )
        {
            return false;
        }
        const int movieDisplayWidth =
            static_cast< int >( static_cast< float >( movieWidth ) * fit );
        const int movieDisplayHeight =
            static_cast< int >( static_cast< float >( movieHeight ) * fit );
        posX = area.x + ( area.width - movieDisplayWidth ) / 2;
        posY = area.y + ( area.height - movieDisplayHeight ) / 2;
        multiplier = fit;
        clearColour = settings.movieLetterboxColour;
        return true;
    }
}

void ModHackManager::InstallEngineHooks()
{
    static std::atomic< bool > sInstalled( false );
    if( sInstalled.exchange( true ) )
    {
        return;
    }
    tSetShaderLoadedCallback( &ModHackManager::ApplyShaderParameterOverrides );
    tSetVideoTextureCallback( &ModHackManager::CreateVideoTexture );
    tSetTextureDestroyedCallback(
        &VideoTextureSupportHack::OnTextureDestroyed );
    Scrooby::SetTextOverrideProc( &ScroobyTextOverride );
    ::radMovieSetAspectRatioSupportProc( &AspectRatioMovieRectCallback );
    OggVorbisSupportHack::Install();
    LuaGameBridge::Install();
}

bool ModHackManager::IsDynamicTreeEntityLimitsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::DynamicTreeNodeEntityLimits );
}

bool ModHackManager::IsAdditionalScriptFunctionalityEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::AdditionalScriptFunctionality );
}

bool ModHackManager::IsFileSystemRcfsEnabled()
{
    return MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::FileSystemRCFs );
}

int ModHackManager::GetMissionSkipFailCount( int levelIndex,
                                             int missionIndex,
                                             int fallback )
{
    return CustomMissionSkipFailCountsHack::GetSkipFailCount(
        levelIndex, missionIndex, fallback );
}

std::string ModHackManager::GetSkinPreviewAnimationName(
    int levelIndex, const char* fallback )
{
    return CustomSkinPreviewAnimationsHack::GetPreviewAnimationName(
        levelIndex, fallback );
}

bool ModHackManager::GetCarShopConfig( int levelIndex, const char* jointName,
                                       std::string& character,
                                       bool& hasCharacter,
                                       std::string& conversation,
                                       bool& hasConversation )
{
    character.clear();
    hasCharacter = false;
    conversation.clear();
    hasConversation = false;
    CustomShopSupportHack::CarShopConfig config;
    if( !CustomShopSupportHack::GetCarShopConfig( levelIndex, jointName,
                                                  config ) )
    {
        return false;
    }
    character = config.character;
    hasCharacter = config.hasCharacter;
    conversation = config.conversation;
    hasConversation = config.hasConversation;
    return true;
}

bool ModHackManager::GetSkinShopConfig(
    int levelIndex, const char* locatorName,
    CustomShopSupportHack::SkinShopConfig& out )
{
    return CustomShopSupportHack::GetSkinShopConfig( levelIndex, locatorName,
                                                     out );
}

void ModHackManager::SetActiveSkinShop( int levelIndex,
                                        const char* locatorName )
{
    CustomShopSupportHack::SetActiveSkinShop( levelIndex, locatorName );
}

bool ModHackManager::GetActiveSkinShopConfig(
    int levelIndex, CustomShopSupportHack::SkinShopConfig& out )
{
    return CustomShopSupportHack::GetActiveSkinShopConfig( levelIndex, out );
}

void ModHackManager::ClearActiveSkinShop()
{
    CustomShopSupportHack::ClearActiveSkinShop();
}

bool ModHackManager::GetPhoneBoothConfig(
    int levelIndex, const char* locatorName,
    CustomShopSupportHack::PhoneBoothConfig& out )
{
    return CustomShopSupportHack::GetPhoneBoothConfig( levelIndex,
                                                      locatorName, out );
}

void ModHackManager::SetActivePhoneBooth( int levelIndex,
                                          const char* locatorName )
{
    CustomShopSupportHack::SetActivePhoneBooth( levelIndex, locatorName );
}

bool ModHackManager::GetActivePhoneBoothConfig(
    int levelIndex, CustomShopSupportHack::PhoneBoothConfig& out )
{
    return CustomShopSupportHack::GetActivePhoneBoothConfig( levelIndex,
                                                             out );
}

void ModHackManager::ClearActivePhoneBooth()
{
    CustomShopSupportHack::ClearActivePhoneBooth();
}

std::string ModHackManager::GetSkinShopItemModelPath(
    const CustomShopSupportHack::ShopItem& item )
{
    return CustomShopSupportHack::GetSkinShopItemModelPath( item );
}

std::string ModHackManager::GetPhoneBoothItemModelPath(
    const CustomShopSupportHack::ShopItem& item )
{
    return CustomShopSupportHack::GetPhoneBoothItemModelPath( item );
}

bool ModHackManager::HasCharacterAnimationSet( const char* skinName )
{
    if( skinName == NULL || skinName[ 0 ] == '\0' )
    {
        return false;
    }
    const std::string name( skinName );
    if( name.size() > 63 ||
        name.find( '/' ) != std::string::npos ||
        name.find( '\\' ) != std::string::npos ||
        name.find( ".." ) != std::string::npos )
    {
        return false;
    }

    // Cache existence checks per content revision. The base game lookup
    // scans cement indexes once and reuses the result for repeated previews.
    static std::mutex cacheMutex;
    static unsigned long long cacheRevision = ~0ull;
    static std::map< std::string, bool > cache;
    const unsigned long long revision =
        MobileModLoader::GetModContentRevision();
    {
        std::lock_guard< std::mutex > lock( cacheMutex );
        if( cacheRevision != revision )
        {
            cacheRevision = revision;
            cache.clear();
        }
        const std::map< std::string, bool >::const_iterator it =
            cache.find( name );
        if( it != cache.end() )
        {
            return it->second;
        }
    }

    const std::string choreoPath = "art\\chars\\" + name + ".cho";
    const std::string animPath =
        "art\\chars\\" + name.substr( 0, 6 ) + "_a.p3d";
    const bool exists =
        MobileModLoader::GameFileExists( choreoPath ) &&
        MobileModLoader::GameFileExists( animPath );
    {
        std::lock_guard< std::mutex > lock( cacheMutex );
        if( cacheRevision == revision )
        {
            cache[ name ] = exists;
        }
    }
    return exists;
}

bool ModHackManager::Is3DPhoneBoothPreviewEnabled()
{
    return PhoneBoothPreviewSupport3DHack::IsEnabled();
}

std::string ModHackManager::GetPhoneBoothPreviewBackgroundPath()
{
    return PhoneBoothPreviewSupport3DHack::GetConfig().backgroundPath;
}

bool ModHackManager::GetPhoneBoothPreviewFullScreen( bool fallback )
{
    if( !PhoneBoothPreviewSupport3DHack::IsEnabled() )
    {
        return fallback;
    }
    return PhoneBoothPreviewSupport3DHack::GetConfig().fullScreen;
}

bool ModHackManager::GetPhoneBoothPreviewDarkenLockedCars( bool fallback )
{
    if( !PhoneBoothPreviewSupport3DHack::IsEnabled() )
    {
        return fallback;
    }
    return PhoneBoothPreviewSupport3DHack::GetConfig().darkenLockedCars;
}

float ModHackManager::GetPhoneBoothPreviewRadius( float fallback )
{
    if( !PhoneBoothPreviewSupport3DHack::IsEnabled() )
    {
        return fallback;
    }
    return PhoneBoothPreviewSupport3DHack::GetConfig().radius;
}

bool ModHackManager::IsNoBonusGameEnabled()
{
    return NoBonusGameHack::IsEnabled();
}

bool ModHackManager::IsIncreasedVideoResolutionSupportEnabled()
{
    return IncreasedVideoResolutionSupportHack::IsEnabled();
}

bool ModHackManager::IsCustomAnimationSetSupportEnabled()
{
    return CustomAnimationSetSupportHack::IsEnabled();
}

bool ModHackManager::IsWalkerCameraDataSupportEnabled()
{
    return WalkerCameraDataSupportHack::IsEnabled();
}

bool ModHackManager::IsNoMainMenuCameraAnimationsEnabled()
{
    return NoMainMenuCameraAnimationsHack::IsEnabled();
}

bool ModHackManager::IsAspectRatioSupportEnabled()
{
    return AspectRatioSupportHack::IsEnabled();
}

AspectRatioSupportSettings ModHackManager::GetAspectRatioSupportSettings()
{
    return AspectRatioSupportHack::GetSettings();
}

bool ModHackManager::IsLetterboxEnabled()
{
    return AspectRatioSupportHack::IsLetterboxEnabled();
}

LetterboxSettings ModHackManager::GetLetterboxSettings()
{
    return AspectRatioSupportHack::GetLetterboxSettings();
}

float ModHackManager::GetAspectRatioSupportAspect( float fallbackAspect )
{
    float automaticAspect = fallbackAspect;
    if( p3d::display != NULL )
    {
        const int width = p3d::display->GetWidth();
        const int height = p3d::display->GetHeight();
        if( width > 0 && height > 0 )
        {
            automaticAspect = static_cast< float >( width ) /
                              static_cast< float >( height );
        }
    }
    return AspectRatioSupportHack::GetWorldAspect( fallbackAspect,
                                                   automaticAspect );
}

float ModHackManager::GetAspectRatioSupportWorldFov( float baseFov,
                                                     float aspect )
{
    return AspectRatioSupportHack::GetWorldFov( baseFov, aspect );
}

bool ModHackManager::IsAspectRatioSupportFeEnabled( bool isHud )
{
    return AspectRatioSupportHack::IsFeCategoryEnabled( isHud );
}

bool ModHackManager::GetAspectRatioSupportFeScale( bool isHud,
                                                   float designAspect,
                                                   float& scaleX,
                                                   float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    float automaticAspect = designAspect;
    if( p3d::display != NULL )
    {
        const int width = p3d::display->GetWidth();
        const int height = p3d::display->GetHeight();
        if( width > 0 && height > 0 )
        {
            automaticAspect = static_cast< float >( width ) /
                              static_cast< float >( height );
        }
    }
    return AspectRatioSupportHack::GetFeScale(
        designAspect, automaticAspect, isHud, scaleX, scaleY );
}

bool ModHackManager::GetAspectRatioSupportHudCoinScale( float cameraAspect,
                                                        float& scaleX,
                                                        float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    float automaticAspect = 4.0f / 3.0f;
    if( p3d::display != NULL )
    {
        const int width = p3d::display->GetWidth();
        const int height = p3d::display->GetHeight();
        if( width > 0 && height > 0 )
        {
            automaticAspect = static_cast< float >( width ) /
                              static_cast< float >( height );
        }
    }
    return AspectRatioSupportHack::GetHudCoinScale(
        cameraAspect, automaticAspect, scaleX, scaleY );
}

bool ModHackManager::GetAspectRatioSupportCursorScale( float& scaleX,
                                                       float& scaleY )
{
    scaleX = 1.0f;
    scaleY = 1.0f;
    float automaticAspect = 4.0f / 3.0f;
    if( p3d::display != NULL )
    {
        const int width = p3d::display->GetWidth();
        const int height = p3d::display->GetHeight();
        if( width > 0 && height > 0 )
        {
            automaticAspect = static_cast< float >( width ) /
                              static_cast< float >( height );
        }
    }
    return AspectRatioSupportHack::GetCursorScale(
        automaticAspect, scaleX, scaleY );
}

bool ModHackManager::IsAspectRatioSupportBonusGameEnabled()
{
    return AspectRatioSupportHack::IsBonusGameEnabled();
}

bool ModHackManager::ShouldAdjustAspectRatioSupportCameraFov(
    const char* cameraName )
{
    return AspectRatioSupportHack::ShouldAdjustCameraFov( cameraName );
}

bool ModHackManager::GetAspectRatioSupportLetterboxLayout(
    int viewportWidth, int viewportHeight, int& x, int& y,
    int& width, int& height, unsigned int& colour )
{
    if( !AspectRatioSupportHack::IsLetterboxEnabled() )
    {
        return false;
    }
    const LetterboxSettings settings =
        AspectRatioSupportHack::GetLetterboxSettings();
    const AspectRatioSupportHack::LetterboxRect rect =
        AspectRatioSupportHack::ComputeAspectFitRect(
            viewportWidth, viewportHeight, settings.aspectRatio );
    if( rect.width <= 0 || rect.height <= 0 )
    {
        return false;
    }
    x = rect.x;
    y = rect.y;
    width = rect.width;
    height = rect.height;
    colour = settings.colour;
    return true;
}

namespace
{
    bool ParseBuiltinBool( const std::string& raw, bool& value )
    {
        std::string lowered;
        lowered.reserve( raw.size() );
        for( std::size_t i = 0; i < raw.size(); ++i )
        {
            char c = raw[ i ];
            if( c >= 'A' && c <= 'Z' )
            {
                c = static_cast< char >( c - 'A' + 'a' );
            }
            lowered.push_back( c );
        }
        if( lowered == "1" || lowered == "true" ||
            lowered == "yes" || lowered == "on" )
        {
            value = true;
            return true;
        }
        if( lowered == "0" || lowered == "false" ||
            lowered == "no" || lowered == "off" )
        {
            value = false;
            return true;
        }
        return false;
    }
}

bool ModHackManager::IsBuiltinHackEnabled( const char* id, bool fallback )
{
    if( id == NULL || id[ 0 ] == '\0' )
    {
        return fallback;
    }
    return MobileModLoader::IsBuiltinHackEnabled( id, fallback );
}

bool ModHackManager::GetBuiltinHackBoolOption( const char* id,
                                               const char* key,
                                               bool fallback )
{
    if( id == NULL || key == NULL )
    {
        return fallback;
    }
    std::string raw;
    if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
    {
        return fallback;
    }
    bool value = fallback;
    if( ParseBuiltinBool( raw, value ) )
    {
        return value;
    }
    char* end = NULL;
    const long parsed = std::strtol( raw.c_str(), &end, 10 );
    if( end != raw.c_str() && *end == '\0' )
    {
        return parsed != 0;
    }
    return fallback;
}

int ModHackManager::GetBuiltinHackIntOption( const char* id,
                                             const char* key,
                                             int fallback )
{
    if( id == NULL || key == NULL )
    {
        return fallback;
    }
    std::string raw;
    if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
    {
        return fallback;
    }
    char* end = NULL;
    const long parsed = std::strtol( raw.c_str(), &end, 10 );
    if( end == raw.c_str() || *end != '\0' )
    {
        return fallback;
    }
    return static_cast< int >( parsed );
}

float ModHackManager::GetBuiltinHackFloatOption( const char* id,
                                                 const char* key,
                                                 float fallback )
{
    if( id == NULL || key == NULL )
    {
        return fallback;
    }
    std::string raw;
    if( !MobileModLoader::GetBuiltinHackOption( id, key, raw ) )
    {
        return fallback;
    }
    char* end = NULL;
    const double parsed = std::strtod( raw.c_str(), &end );
    if( end == raw.c_str() || *end != '\0' )
    {
        return fallback;
    }
    return static_cast< float >( parsed );
}

void ModHackManager::ApplyBuiltinBootOptions()
{
    InstallEngineHooks();
    if( IsBuiltinHackEnabled( ModHackIds::NoAudio ) )
    {
        CommandLineOptions::HandleOption( "MUTE" );
    }
    if( IsBuiltinHackEnabled( ModHackIds::NoTraffic ) )
    {
        CommandLineOptions::HandleOption( "NOTRAFFIC" );
    }
    if( IsBuiltinHackEnabled( ModHackIds::NoPedestrians ) )
    {
        CommandLineOptions::HandleOption( "NOPEDS" );
    }
    if( IsBuiltinHackEnabled( ModHackIds::NoIntroductionMovies ) )
    {
        CommandLineOptions::HandleOption( "SKIPMOVIE" );
    }
}
