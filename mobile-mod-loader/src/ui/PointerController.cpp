#include "PointerController.h"

namespace MobileModLoader
{
    namespace Ui
    {
        PointerController::PointerController()
        {
            Reset();
        }

        void PointerController::Reset()
        {
            m_Active = false;
            m_Scrolling = false;
            m_StartY = 0.0f;
            m_LastY = 0.0f;
            m_Hit = Hit();
        }

        Hit PointerController::OnDown( const Model& model, float x, float y )
        {
            m_Active = true;
            m_Scrolling = false;
            m_StartY = y;
            m_LastY = y;
            m_Hit = model.HitTest( x, y );
            return m_Hit;
        }

        void PointerController::OnMove( Model& model, float x, float y )
        {
            (void)x;
            if( !m_Active || m_Hit.action != Action::List )
            {
                return;
            }

            const float threshold = 8.0f * model.GetScale();
            if( !m_Scrolling &&
                ( y - m_StartY > threshold || m_StartY - y > threshold ) )
            {
                m_Scrolling = true;
            }
            if( m_Scrolling )
            {
                model.ScrollBy( m_LastY - y );
            }
            m_LastY = y;
        }

        Hit PointerController::OnUp( const Model& model, float x, float y )
        {
            if( !m_Active )
            {
                return Hit();
            }

            Hit released;
            if( !m_Scrolling && model.HitTest( x, y ) == m_Hit )
            {
                released = m_Hit;
            }
            Reset();
            return released;
        }

        bool PointerController::IsActive() const
        {
            return m_Active;
        }

        bool PointerController::IsScrolling() const
        {
            return m_Scrolling;
        }
    }
}
