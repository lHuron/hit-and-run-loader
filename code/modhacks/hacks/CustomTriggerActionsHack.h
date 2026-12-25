#ifndef MODHACKS_CUSTOMTRIGGERACTIONSHACK_H
#define MODHACKS_CUSTOMTRIGGERACTIONSHACK_H

//=============================================================================
// Custom Trigger Actions hack (CustomTriggerActions.ini)
//=============================================================================

class CustomTriggerActionsHack
{
public:
    struct TriggerAction
    {
        TriggerAction()
            : locatorType( -1 ), numLocatorNames( 0 ), actionValue( 0 )
        {
            triggerName[ 0 ] = '\0';
            actionName[ 0 ] = '\0';
            actionType[ 0 ] = '\0';
            conditionName[ 0 ] = '\0';
            conditionType[ 0 ] = '\0';
            for( int i = 0; i < 8; ++i )
            {
                locatorNames[ i ][ 0 ] = '\0';
            }
        }

        char triggerName[ 64 ];
        int locatorType;
        char locatorNames[ 8 ][ 64 ];
        int numLocatorNames;
        char actionName[ 64 ];
        char actionType[ 64 ];
        int actionValue;
        char conditionName[ 64 ];
        char conditionType[ 64 ];
    };

    static int GetTriggerActions( TriggerAction* out, int maxOut );
};

#endif // MODHACKS_CUSTOMTRIGGERACTIONSHACK_H
