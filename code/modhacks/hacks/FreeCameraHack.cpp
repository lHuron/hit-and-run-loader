#include <modhacks/hacks/FreeCameraHack.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <camera/supercamcontroller.h>
#include <input/inputmanager.h>
#include <input/usercontroller.h>
#include <p3d/pointcamera.hpp>
#include <worldsim/avatar.h>
#include <worldsim/avatarmanager.h>
#include <worldsim/character/character.h>

#if defined( RAD_ANDROID )
#include <input/touch/touchcameracontroller.h>
#endif

#include <cmath>
#include <mutex>

namespace
{
    const float kDefaultMoveSpeed = 1.0f;
    const float kDefaultRotateSpeed = 1.0f;
    const float kDefaultZoomSpeed = 1.0f;

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    bool sEnabled = false;
    FreeCameraHack::Settings sSettings = {
        kDefaultMoveSpeed, kDefaultRotateSpeed, kDefaultZoomSpeed,
        true, true
    };

    bool sActive = false;
    bool sToggleFreeCamRequested = false;
    bool sToggleNoClipRequested = false;
    bool sNoClip = false;
    Character* sNoClipCharacter = NULL;
    bool sNoClipApplied = false;

    bool sCameraStateValid = false;
    rmt::Vector sPosition;
    float sYaw = 0.0f;
    float sPitch = 0.0f;
    float sFov = 1.363451f;
    float sAspect = 4.0f / 3.0f;

    float ClampFloat( float value, float minimum, float maximum )
    {
        if( value < minimum )
        {
            return minimum;
        }
        if( value > maximum )
        {
            return maximum;
        }
        return value;
    }

    float NormalizeAngle( float angle )
    {
        const float pi = 3.14159265358979323846f;
        const float twoPi = pi * 2.0f;
        while( angle > pi )
        {
            angle -= twoPi;
        }
        while( angle < -pi )
        {
            angle += twoPi;
        }
        return angle;
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sEnabled = ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::FreeCamera, false );
        FreeCameraHack::Settings settings;
        settings.moveSpeed = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::FreeCamera, "MoveSpeed", kDefaultMoveSpeed ),
            0.05f, 50.0f );
        settings.rotateSpeed = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::FreeCamera, "RotateSpeed", kDefaultRotateSpeed ),
            0.05f, 50.0f );
        settings.zoomSpeed = ClampFloat(
            ModHackManager::GetBuiltinHackFloatOption(
                ModHackIds::FreeCamera, "ZoomSpeed", kDefaultZoomSpeed ),
            0.05f, 50.0f );
        settings.invertHorizontalRotationWhenUpsideDown =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FreeCamera,
                "InvertHorizontalRotationWhenUpsideDown", true );
        settings.rotationRespectsRoll =
            ModHackManager::GetBuiltinHackBoolOption(
                ModHackIds::FreeCamera, "RotationRespectsRoll", true );
        sSettings = settings;
        if( !sEnabled )
        {
            sActive = false;
            sToggleFreeCamRequested = false;
            sNoClip = false;
            sToggleNoClipRequested = false;
        }
    }

    void SyncNoClip( bool enabled )
    {
        Character* player = NULL;
        if( GetAvatarManager() != NULL )
        {
            Avatar* avatar = GetAvatarManager()->GetAvatarForPlayer( 0 );
            if( avatar != NULL )
            {
                player = avatar->GetCharacter();
            }
        }

        if( !enabled )
        {
            if( sNoClipApplied && sNoClipCharacter != NULL )
            {
                sNoClipCharacter->SetNoClip( false );
            }
            sNoClipApplied = false;
            sNoClipCharacter = NULL;
            return;
        }

        if( player == NULL )
        {
            return;
        }
        if( sNoClipApplied && sNoClipCharacter != player )
        {
            if( sNoClipCharacter != NULL )
            {
                sNoClipCharacter->SetNoClip( false );
            }
            sNoClipApplied = false;
            sNoClipCharacter = NULL;
        }
        if( !sNoClipApplied || sNoClipCharacter != player )
        {
            if( sNoClipApplied && sNoClipCharacter != NULL )
            {
                sNoClipCharacter->SetNoClip( false );
            }
            player->SetNoClip( true );
            sNoClipCharacter = player;
            sNoClipApplied = true;
        }
        else if( player->GetSolveCollisions() )
        {
            // Re-apply if a state transition restored collisions.
            player->SetNoClip( true );
        }
    }

    float ReadStickAxis( const char* name, unsigned int virtualIndex )
    {
        InputManager* input = InputManager::GetInstance();
        if( input == NULL )
        {
            return 0.0f;
        }
        float value = input->GetValue( 0, virtualIndex );
        UserController* controller = input->GetController( 0 );
        if( controller != NULL )
        {
            const int id = controller->GetIdByName( name );
            if( id >= 0 && static_cast< unsigned int >( id ) != virtualIndex )
            {
                const float physical = controller->GetInputValue(
                    static_cast< unsigned int >( id ) );
                if( std::fabs( physical ) > std::fabs( value ) )
                {
                    value = physical;
                }
            }
        }
        return ClampFloat( value, -1.0f, 1.0f );
    }

    void InitializeFromCamera( tPointCamera* camera )
    {
        if( camera == NULL )
        {
            return;
        }
        sPosition = camera->GetPosition();
        const rmt::Vector target = camera->GetTarget();
        rmt::Vector dir;
        dir.Sub( target, sPosition );
        if( dir.MagnitudeSqr() < 0.0001f )
        {
            dir.Set( 0.0f, 0.0f, 1.0f );
        }
        else
        {
            dir.Normalize();
        }
        sYaw = std::atan2( dir.x, dir.z );
        sPitch = std::asin( ClampFloat( dir.y, -1.0f, 1.0f ) );
        camera->GetFOV( &sFov, &sAspect );
        if( sFov < 0.35f || sFov > 1.8f )
        {
            sFov = 1.363451f;
        }
        if( sAspect <= 0.01f )
        {
            sAspect = 4.0f / 3.0f;
        }
        sCameraStateValid = true;
    }
}

bool FreeCameraHack::IsEnabled()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled;
}

FreeCameraHack::Settings FreeCameraHack::GetSettings()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sSettings;
}

bool FreeCameraHack::IsActive()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled && sActive;
}

bool FreeCameraHack::IsNoClip()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return sEnabled && sNoClip;
}

void FreeCameraHack::RequestToggleFreeCam()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( sEnabled )
    {
        sToggleFreeCamRequested = true;
    }
}

void FreeCameraHack::RequestToggleNoClip()
{
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    if( sEnabled )
    {
        sToggleNoClipRequested = true;
    }
}

bool FreeCameraHack::Update( unsigned int milliseconds, tPointCamera* camera,
                             SuperCamController* controller )
{
    FreeCameraHack::Settings settings;
    bool active = false;
    bool enabled = false;
    bool noClip = false;
    bool toggleFreeCam = false;
    {
        std::lock_guard< std::mutex > lock( sMutex );
        ReloadIfNeeded();
        if( sToggleNoClipRequested )
        {
            sToggleNoClipRequested = false;
            sNoClip = !sNoClip;
        }
        if( !sEnabled )
        {
            sActive = false;
            sNoClip = false;
        }
        enabled = sEnabled;
        noClip = sNoClip;
        if( sToggleFreeCamRequested )
        {
            sToggleFreeCamRequested = false;
            if( sEnabled )
            {
                toggleFreeCam = true;
            }
        }
        if( toggleFreeCam )
        {
            sActive = !sActive;
            if( sActive )
            {
                InitializeFromCamera( camera );
            }
        }
        active = sEnabled && sActive && camera != NULL;
        if( !active )
        {
            sActive = false;
        }
        settings = sSettings;
    }

    SyncNoClip( noClip && enabled );

    if( !active )
    {
        return false;
    }
    if( camera == NULL )
    {
        return false;
    }
    if( !sCameraStateValid )
    {
        InitializeFromCamera( camera );
    }

    unsigned int dtMs = milliseconds;
    if( dtMs > 250u )
    {
        dtMs = 250u;
    }
    const float dt = static_cast< float >( dtMs ) * 0.001f;

    float touchLookX = 0.0f;
    float touchLookY = 0.0f;
    float touchZoom = 0.0f;
#if defined( RAD_ANDROID )
    TouchCameraController::GetInstance().ConsumeOrbitInput(
        touchLookX, touchLookY, touchZoom );
#endif

    float gamepadLookX = 0.0f;
    float gamepadLookY = 0.0f;
    float ascend = 0.0f;
    float descend = 0.0f;
    if( controller != NULL )
    {
        gamepadLookX = controller->GetValue( SuperCamController::stickX );
        gamepadLookY = controller->GetValue( SuperCamController::stickY );
        ascend = controller->GetValue( SuperCamController::zToggle );
        descend = controller->GetValue( SuperCamController::lookToggle );
    }

    const float rotateSpeed = settings.rotateSpeed;
    float yawDelta = touchLookX * 16.0f * rotateSpeed +
                     gamepadLookX * 0.0025f *
                         static_cast< float >( dtMs ) * rotateSpeed;
    float pitchDelta = -touchLookY * 14.0f * rotateSpeed +
                       gamepadLookY * 0.0018f *
                           static_cast< float >( dtMs ) * rotateSpeed;
    if( settings.invertHorizontalRotationWhenUpsideDown )
    {
        // The free camera keeps world-up and has no roll, but preserve the
        // option handling so Gamepad look stays predictable when looking
        // almost straight up/down.
        const float cosPitch = std::cos( sPitch );
        if( cosPitch < 0.15f )
        {
            yawDelta *= 0.5f;
        }
    }
    sYaw = NormalizeAngle( sYaw + yawDelta );
    sPitch = ClampFloat( sPitch + pitchDelta, -1.45f, 1.45f );

    const float zoomScale = settings.zoomSpeed;
    if( std::fabs( touchZoom ) > 0.00001f )
    {
        sFov = ClampFloat( sFov - touchZoom * 0.6f * zoomScale,
                           0.35f, 1.8f );
    }

    const float moveX = ReadStickAxis( "LeftStickX", InputManager::LeftStickX );
    const float moveY = ReadStickAxis( "LeftStickY", InputManager::LeftStickY );

    const float sinYaw = std::sin( sYaw );
    const float cosYaw = std::cos( sYaw );
    const float sinPitch = std::sin( sPitch );
    const float cosPitch = std::cos( sPitch );

    rmt::Vector forward( sinYaw * cosPitch, sinPitch, cosYaw * cosPitch );
    rmt::Vector right( cosYaw, 0.0f, -sinYaw );

    const float speed = 18.0f * settings.moveSpeed;
    const float moveDistance = speed * dt;
    sPosition.ScaleAdd( moveY * moveDistance, forward );
    sPosition.ScaleAdd( moveX * moveDistance, right );
    const float vertical = ( ascend - descend ) * moveDistance;
    sPosition.y += vertical;

    // rmt::Vector's default constructor leaves the components uninitialized;
    // use the 3-argument ScaleAdd so the target is sPosition + forward * 10.
    rmt::Vector target;
    target.ScaleAdd( sPosition, 10.0f, forward );
    rmt::Vector up( 0.0f, 1.0f, 0.0f );

    camera->SetPosition( sPosition );
    camera->SetTarget( target );
    camera->SetUpVector( up );
    camera->SetTwist( 0.0f );
    float renderAspect = ModHackManager::GetAspectRatioSupportAspect( sAspect );
    float renderFov =
        ModHackManager::GetAspectRatioSupportWorldFov( sFov, renderAspect );
    camera->SetFOVEx( sFov, renderFov, renderAspect );
    return true;
}

void FreeCameraHack::Reset()
{
    std::lock_guard< std::mutex > lock( sMutex );
    sActive = false;
    sCameraStateValid = false;
    sToggleFreeCamRequested = false;
    sToggleNoClipRequested = false;
    sNoClip = false;
    SyncNoClip( false );
}
