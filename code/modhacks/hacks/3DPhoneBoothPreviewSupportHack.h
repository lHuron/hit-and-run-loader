#ifndef MODHACKS_3DPHONEBOOTHPREVIEWSUPPORTHACK_H
#define MODHACKS_3DPHONEBOOTHPREVIEWSUPPORTHACK_H

//=============================================================================
// 3DPhoneBoothPreviewSupport.
//
// Reads 3DPhoneBoothPreviewSupport.ini:
//   [Miscellaneous]
//   BackgroundPath=art\\frontend\\scrooby\\resource\\pure3d\\phonebg.p3d
//   DarkenLockedCars=1
//   FullScreen=0
//   Radius=3.6
//=============================================================================

#include <string>

class PhoneBoothPreviewSupport3DHack
{
public:
    struct Config
    {
        Config();

        std::string backgroundPath;
        bool darkenLockedCars;
        bool fullScreen;
        float radius;
    };

    static bool IsEnabled();
    static Config GetConfig();
};

#endif // MODHACKS_3DPHONEBOOTHPREVIEWSUPPORTHACK_H
