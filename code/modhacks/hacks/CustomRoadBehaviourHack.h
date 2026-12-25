#ifndef MODHACKS_CUSTOMROADBEHAVIOURHACK_H
#define MODHACKS_CUSTOMROADBEHAVIOURHACK_H

//=============================================================================
// Custom Road Behaviour hack
//
// Parses CustomRoadBehaviour.xml:
//   <Level Index="0"><Road Name="Road006">
//       <Behaviour Name="DisableTrafficGroundSnapping" Value="true" />
//   </Road></Level>
//
// Recognised behaviours:
//   DisableTrafficGroundSnapping (bool)
//   UTurnTolerance                (float, 0..1, default 0.05)
//=============================================================================

class CustomRoadBehaviourHack
{
public:
    static bool DisableTrafficGroundSnapping( int levelIndex,
                                              const char* roadName );
    static float GetUTurnTolerance( int levelIndex, const char* roadName,
                                    float defaultTolerance );
};

#endif // MODHACKS_CUSTOMROADBEHAVIOURHACK_H
