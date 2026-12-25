#ifndef MOBILE_MOD_LOADER_POINTER_CONTROLLER_H
#define MOBILE_MOD_LOADER_POINTER_CONTROLLER_H

#include "UiModel.h"

namespace MobileModLoader
{
    namespace Ui
    {
        // Pure touch/mouse gesture state: distinguishes a tap from a drag
        // inside the mod list. No SDL dependency, so it is unit testable.
        class PointerController
        {
        public:
            PointerController();

            void Reset();

            Hit OnDown( const Model& model, float x, float y );
            void OnMove( Model& model, float x, float y );

            // Returns the action to activate, or Action::None when the gesture
            // was a scroll or ended outside the pressed control.
            Hit OnUp( const Model& model, float x, float y );

            bool IsActive() const;
            bool IsScrolling() const;

        private:
            bool m_Active;
            bool m_Scrolling;
            float m_StartY;
            float m_LastY;
            Hit m_Hit;
        };
    }
}

#endif // MOBILE_MOD_LOADER_POINTER_CONTROLLER_H
