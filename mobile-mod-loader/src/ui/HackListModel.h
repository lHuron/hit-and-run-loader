#ifndef MOBILE_MOD_LOADER_HACK_LIST_MODEL_H
#define MOBILE_MOD_LOADER_HACK_LIST_MODEL_H

#include "MobileModLoader.h"
#include "compat/HackRegistry.h"
#include "settings/ModSettings.h"

#include <string>
#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        // One row of the Hacks screen. Status and activation are derived from
        // the real registry and the enabled mods; the switches are read-only
        // indicators (this port has no independent hack enable/disable).
        struct HackRow
        {
            HackRow()
                : status( CapabilityStatus::Unsupported ),
                  active( false ),
                  switchOn( false ),
                  builtin( false ),
                  canToggle( false ),
                  hasOptions( false ),
                  displayOrder( -1 )
            {
            }

            std::string id;           // canonical hack id
            std::string title;        // display name
            std::string description;  // human-readable explanation or reason
            std::string statusLabel;  // HABILITADO / DESHABILITADO / NO APLICA / NO DISPONIBLE
            std::string activatedBy;  // "Activado por: ..." or empty
            std::string category;     // built-in launcher category
            CapabilityStatus status;
            bool active;   // built-in enabled or required by an enabled mod
            bool switchOn; // visual switch state
            bool builtin;  // launcher built-in hack (user toggle)
            bool canToggle;
            bool hasOptions; // this build exposes [HackOptions] rows in the UI
            int displayOrder; // Hacks-tab order from HackRegistry::Entry
        };

        // One option a built-in hack reads from [HackOptions] in
        // ModLoader.ini. The catalog is explicit per hack: hacks without a
        // catalog entry have no options available and their gear is shown
        // locked in the Hacks tab.
        enum class HackOptionType
        {
            Toggle,
            Choice,
            Number
        };

        struct HackOptionDefinition
        {
            HackOptionDefinition()
                : type( HackOptionType::Toggle ),
                  minimumValue( 0.0f ),
                  maximumValue( 0.0f )
            {
            }

            std::string key;
            std::string title;
            HackOptionType type;
            std::string defaultValue;
            std::vector< std::string > optionLabels; // shown in the modal
            std::vector< std::string > optionValues; // persisted in ModLoader.ini
            float minimumValue; // inclusive range for Number options
            float maximumValue;
        };

        std::vector< HackOptionDefinition >
        GetHackOptionDefinitions( const std::string& hackId );
        bool HackHasOptions( const std::string& hackId );

        // Pure model for the Hacks section: no SDL, no game state.
        class HackListModel
        {
        public:
            HackListModel();

            void SetSource( const ModManager& mods );
            void SetSource( const HackRegistry& registry,
                            const std::vector< ModInfo >& mods,
                            const ModSettings* settings = NULL );

            const std::vector< HackRow >& GetRows() const;
            unsigned int GetCount() const;
            unsigned int GetActiveCount() const;
            unsigned int GetUnavailableCount() const;

        private:
            std::vector< HackRow > m_Rows;
        };
    }
}

#endif // MOBILE_MOD_LOADER_HACK_LIST_MODEL_H
