#ifndef DATA_CUSTOMSAVEDATA_H
#define DATA_CUSTOMSAVEDATA_H

//=============================================================================
// CustomSaveData / CustomModSaveData bridge
//
// Hooks the game save flow into the <save>.mmldata sidecar and exposes a
// small in-memory key/value API for mod-specific custom save data. The base
// save file is never modified.
//=============================================================================

#include <string>
#include <utility>
#include <vector>

struct SaveGameInfoData;

namespace CustomSaveData
{
    void OnLoadComplete( unsigned int slot, const SaveGameInfoData* info );
    void OnSaveComplete( unsigned int slot, const SaveGameInfoData* info );
    void OnDeleteGame( const char* fileName );
    void OnResetGame();

    // Generic mod save data session API (active save). Entries are persisted
    // on the next save when CustomSaveData/CustomModSaveData is available.
    bool GetValue( const char* name, std::string& value );
    void SetValue( const char* name, const std::string& value );
    void RemoveValue( const char* name );
    void GetValues( std::vector< std::pair< std::string, std::string > >& values );
    void ClearSession();
}

#endif // DATA_CUSTOMSAVEDATA_H
