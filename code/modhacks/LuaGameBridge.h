#ifndef MODHACKS_LUAGAMEBRIDGE_H
#define MODHACKS_LUAGAMEBRIDGE_H

//=============================================================================
// Registers the engine-backed launcher Lua functions (GetCurrentCar,
// GetCoins, IsLevelMissionCompleted, custom save data access, ...). The
// callbacks query engine singletons lazily when Lua executes.
//=============================================================================

class LuaGameBridge
{
public:
    static void Install();
};

#endif // MODHACKS_LUAGAMEBRIDGE_H
