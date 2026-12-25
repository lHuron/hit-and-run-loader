#ifndef MODHACKS_RESTOREWASPDESTROYDIALOGHACK_H
#define MODHACKS_RESTOREWASPDESTROYDIALOGHACK_H

//=============================================================================
// Restore Wasp Destroy Dialog hack
//
// FCM requests it through OptionalHack=RestoreWaspDestroyDialog. Restores the
// wasp-camera destroy dialog by emitting EVENT_BREAK_CAMERA_OR_BOX when an
// actor is destroyed. RestoreWaspDestroyDialog.ini's
// DisableObjectDestroyDialog=1 suppresses the shared dialog event only for
// DestroyObject props (such as power couplings), never for wasp cameras.
//=============================================================================

class RestoreWaspDestroyDialogHack
{
public:
    static bool IsEnabled();
    static bool IsObjectDestroyDialogDisabled();
};

#endif // MODHACKS_RESTOREWASPDESTROYDESTROYDIALOGHACK_H
