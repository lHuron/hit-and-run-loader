//===========================================================================
// Copyright (C) 2003 Radical Entertainment Ltd.  All rights reserved.
//
// Authors:     Tony Chu
//
// Revisions		Date			Author	    Revision
//                  2003/02/26		TChu		Created
//
//===========================================================================

//===========================================================================
// Includes
//===========================================================================

#include <presentation/gui/guitextbible.h>

#include <App.h>
#include <TextBible.h>
#include <raddebug.hpp>

#include <sound/soundmanager.h>

#include <modhacks/ModHackManager.h>
#include <MobileModLoader.h>

Scrooby::TextBible* CGuiTextBible::s_textBible = NULL;
Scrooby::XLLanguage CGuiTextBible::s_currentLanguage = Scrooby::XL_ENGLISH;

//===========================================================================
// Public Member Functions
//===========================================================================

CGuiTextBible::CGuiTextBible()
{
}

CGuiTextBible::~CGuiTextBible()
{
    s_textBible = NULL;
}

void
CGuiTextBible::SetTextBible( const char* textBible )
{
    rAssert( textBible != NULL );
    s_textBible = Scrooby::App::GetInstance()->GetTextBible( textBible );
}

P3D_UNICODE*
CGuiTextBible::GetLocalizedText( const char* stringID )
{
    rAssert( stringID != NULL );

    // Enabled mods may override text through CustomText/<language>.ini.
    P3D_UNICODE* overrideText = ModHackManager::GetTextOverride( stringID );
    if( overrideText != NULL )
    {
        return overrideText;
    }

    rAssert( s_textBible != NULL );

    P3D_UNICODE* localizedText = static_cast<P3D_UNICODE*>( s_textBible->GetWChar( stringID ) );

/*
#ifndef RAD_RELEASE
    if( localizedText == NULL )
    {
        char msg[ 256 ];
        sprintf( msg, "Can't find text bible string for entry: %s!", stringID );
        rTuneWarningMsg( false, msg );
    }
#endif
*/

    return localizedText;
}

void
CGuiTextBible::SetCurrentLanguage( const Scrooby::XLLanguage language )
{
    Scrooby::App::GetInstance()->SetLocalizationLanguage( language );

    s_currentLanguage = language;

    // CustomText language files are named after the language.
    const char* languageName = "English";
    const char* languageCode = "E";
    switch( language )
    {
    case Scrooby::XL_FRENCH:  languageName = "French";  languageCode = "F"; break;
    case Scrooby::XL_GERMAN:  languageName = "German";  languageCode = "G"; break;
    case Scrooby::XL_SPANISH: languageName = "Spanish"; languageCode = "S"; break;
    default: break;
    }
    ModHackManager::OnLanguageChanged( languageName );
    // The Lua GetGameLanguage() global reports the language the engine is
    // actually using, not the device locale.
    MobileModLoader::SetGameLanguage( languageCode );

    GetSoundManager()->SetDialogueLanguage( language );
}

Scrooby::XLLanguage
CGuiTextBible::GetCurrentLanguage()
{
    return s_currentLanguage;
}

bool CGuiTextBible::IsTextBibleLoaded()
{
    return s_textBible != NULL;
}


