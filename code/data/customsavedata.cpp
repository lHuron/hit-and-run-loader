#include <data/customsavedata.h>

#include <data/gamedatamanager.h>
#include <data/savegameinfo.h>
#include <modhacks/hacks/CustomSaveDataHack.h>
#include <modhacks/ModHackManager.h>
#include <ModHackIds.h>
#include <MobileModLoader.h>
#include <worldsim/coins/coinmanager.h>
#include <raddebug.hpp>

#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace
{
    struct SlotIdentity
    {
        SlotIdentity() : valid( false ) {}
        bool valid;
        MobileModLoader::CustomSaveDataMetadata metadata;
    };

    SlotIdentity sSlotIdentity[ 8 ];
    std::map< std::string, std::string > sEntries;

    MobileModLoader::CustomSaveDataMetadata ToMetadata(
        const SaveGameInfoData* data )
    {
        MobileModLoader::CustomSaveDataMetadata metadata;
        if( data == NULL )
        {
            return metadata;
        }
        metadata.magicNumber = data->m_magicNumber;
        metadata.year = data->m_timeStamp.m_Year;
        metadata.month = data->m_timeStamp.m_Month;
        metadata.day = data->m_timeStamp.m_Day;
        metadata.hour = data->m_timeStamp.m_Hour;
        metadata.minute = data->m_timeStamp.m_Minute;
        metadata.second = data->m_timeStamp.m_Second;
        metadata.level = data->m_level;
        metadata.mission = data->m_mission;
        metadata.fileSize = data->m_fileSize;
        return metadata;
    }

    std::string SaveFileNameForSlot( unsigned int slot )
    {
        char filename[ 32 ];
        GetGameDataManager()->FormatSavedGameFilename( filename,
                                                       sizeof( filename ),
                                                       slot );
        return std::string( filename );
    }

    bool PerLevelCoinsEnabled()
    {
        return ModHackManager::IsBuiltinHackEnabled(
            ModHackIds::PerLevelCoinCount );
    }

    std::string PerLevelKey( int levelIndex )
    {
        return std::string( "PerLevelCoinCount/bank." ) +
               std::to_string( levelIndex );
    }

    void CollectPerLevelBanks(
        std::map< std::string, std::string >& entries )
    {
        if( !PerLevelCoinsEnabled() )
        {
            return;
        }
        CoinManager* coins = GetCoinManager();
        if( coins == NULL )
        {
            return;
        }
        for( int i = 0; i < 7; ++i )
        {
            int value = 0;
            if( coins->GetStoredPerLevelBank( i, value ) )
            {
                entries[ PerLevelKey( i ) ] = std::to_string( value );
            }
        }
    }

    void ApplyPerLevelEntry( const std::string& name,
                             const std::string& value )
    {
        if( !PerLevelCoinsEnabled() )
        {
            return;
        }
        const std::string prefix = "PerLevelCoinCount/bank.";
        if( name.size() <= prefix.size() ||
            name.compare( 0, prefix.size(), prefix ) != 0 )
        {
            return;
        }
        const std::string suffix = name.substr( prefix.size() );
        if( suffix.empty() )
        {
            return;
        }
        char* end = NULL;
        const long index = std::strtol( suffix.c_str(), &end, 10 );
        if( end == suffix.c_str() || *end != '\0' ||
            index < 0 || index >= 7 )
        {
            return;
        }
        char* valueEnd = NULL;
        const long parsed = std::strtol( value.c_str(), &valueEnd, 10 );
        if( valueEnd == value.c_str() || *valueEnd != '\0' ||
            parsed < 0 )
        {
            return;
        }
        CoinManager* coins = GetCoinManager();
        if( coins != NULL )
        {
            coins->SetStoredPerLevelBank(
                static_cast< int >( index ),
                static_cast< int >( parsed ) );
        }
    }
}

namespace CustomSaveData
{
    void OnLoadComplete( unsigned int slot, const SaveGameInfoData* info )
    {
        if( slot >= 8 || info == NULL )
        {
            return;
        }
        if( !CustomSaveDataHack::IsCustomSaveDataEnabled() )
        {
            return;
        }

        const MobileModLoader::CustomSaveDataMetadata metadata =
            ToMetadata( info );
        const std::string saveFileName = SaveFileNameForSlot( slot );

        sEntries.clear();
        CoinManager* coins = GetCoinManager();
        if( coins != NULL )
        {
            coins->ResetPerLevelBanks();
        }

        std::vector< MobileModLoader::CustomSaveDataEntry > loaded;
        std::string message;
        const bool ok = MobileModLoader::LoadCustomSaveData(
            saveFileName, metadata, loaded, message );
        if( ok )
        {
            for( std::size_t i = 0; i < loaded.size(); ++i )
            {
                sEntries[ loaded[ i ].name ] = loaded[ i ].value;
                ApplyPerLevelEntry( loaded[ i ].name, loaded[ i ].value );
            }
        }

        sSlotIdentity[ slot ].valid = true;
        sSlotIdentity[ slot ].metadata = metadata;

        rReleasePrintf( "[CustomSaveData] load slot %u (%s): %s\n",
                        slot + 1, saveFileName.c_str(), message.c_str() );
    }

    void OnSaveComplete( unsigned int slot, const SaveGameInfoData* info )
    {
        if( slot >= 8 || info == NULL )
        {
            return;
        }
        if( !CustomSaveDataHack::IsCustomSaveDataEnabled() )
        {
            return;
        }

        const MobileModLoader::CustomSaveDataMetadata metadata =
            ToMetadata( info );
        const std::string saveFileName = SaveFileNameForSlot( slot );

        std::map< std::string, std::string > merged = sEntries;
        CollectPerLevelBanks( merged );

        std::vector< MobileModLoader::CustomSaveDataEntry > entries;
        entries.reserve( merged.size() );
        for( std::map< std::string, std::string >::const_iterator it =
                 merged.begin(); it != merged.end(); ++it )
        {
            entries.push_back( MobileModLoader::CustomSaveDataEntry(
                it->first, it->second ) );
        }

        std::string message;
        const bool ok = MobileModLoader::SaveCustomSaveData(
            saveFileName, metadata,
            sSlotIdentity[ slot ].valid
                ? &sSlotIdentity[ slot ].metadata : NULL,
            entries, message );
        if( ok )
        {
            sSlotIdentity[ slot ].valid = true;
            sSlotIdentity[ slot ].metadata = metadata;
        }

        rReleasePrintf( "[CustomSaveData] save slot %u (%s): %s\n",
                        slot + 1, saveFileName.c_str(), message.c_str() );
    }

    void OnDeleteGame( const char* fileName )
    {
        if( fileName == NULL || fileName[ 0 ] == '\0' )
        {
            return;
        }
        const std::string name( fileName );
        if( name.size() >= 5 && name.compare( 0, 4, "Save" ) == 0 )
        {
            const char digit = name[ 4 ];
            if( digit >= '1' && digit <= '8' )
            {
                sSlotIdentity[ digit - '1' ].valid = false;
            }
        }
        MobileModLoader::DeleteCustomSaveData( name );
    }

    void OnResetGame()
    {
        sEntries.clear();
        for( unsigned int i = 0; i < 8; ++i )
        {
            sSlotIdentity[ i ].valid = false;
        }
        CoinManager* coins = GetCoinManager();
        if( coins != NULL )
        {
            coins->ResetPerLevelBanks();
        }
    }

    bool GetValue( const char* name, std::string& value )
    {
        value.clear();
        if( name == NULL || name[ 0 ] == '\0' )
        {
            return false;
        }
        const std::map< std::string, std::string >::const_iterator it =
            sEntries.find( name );
        if( it == sEntries.end() )
        {
            return false;
        }
        value = it->second;
        return true;
    }

    void SetValue( const char* name, const std::string& value )
    {
        if( name == NULL || name[ 0 ] == '\0' )
        {
            return;
        }
        sEntries[ name ] = value;
    }

    void RemoveValue( const char* name )
    {
        if( name == NULL || name[ 0 ] == '\0' )
        {
            return;
        }
        sEntries.erase( name );
    }

    void GetValues(
        std::vector< std::pair< std::string, std::string > >& values )
    {
        values.clear();
        values.reserve( sEntries.size() );
        for( std::map< std::string, std::string >::const_iterator it =
                 sEntries.begin(); it != sEntries.end(); ++it )
        {
            values.push_back( std::make_pair( it->first, it->second ) );
        }
    }

    void ClearSession()
    {
        sEntries.clear();
    }
}
