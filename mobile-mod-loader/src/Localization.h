#ifndef MOBILE_MOD_LOADER_LOCALIZATION_H
#define MOBILE_MOD_LOADER_LOCALIZATION_H

#include <string>

namespace MobileModLoader
{
    namespace Localization
    {
        enum class Language
        {
            Spanish = 0,
            English,
            French,
            PortugueseBrazil,
            German
        };

        Language GetLanguage();
        void SetLanguage( Language language );

        // Returns the active language's member of a five-language set. The
        // Spanish string is also the fallback for unknown languages.
        const char* Pick( const char* es, const char* en, const char* fr,
                          const char* pt, const char* de );

        // Looks up translations for the existing Spanish UI strings. Unknown
        // strings are returned unchanged so technical/internal text never
        // disappears in non-Spanish languages.
        const char* FromSpanish( const char* spanishText );

        bool ParseLanguage( const std::string& raw, Language& language );
        const char* LanguageCode( Language language );
        const char* LanguageDisplayName( Language language );
        Language NextLanguage( Language language );
    }
}

#endif // MOBILE_MOD_LOADER_LOCALIZATION_H
