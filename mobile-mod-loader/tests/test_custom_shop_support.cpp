// Host tests for CustomShopSupportHack XML parsing, selector matching and
// active shop configuration. Uses synthetic LSPA archives and the real Mobile
// Mod Loader snapshot so no game, RAD or Android code is required.

#include "MobileModLoader.h"
#include "ModHackIds.h"
#include "vfs/ModContentRegistry.h"

#include "modhacks/hacks/CustomLimitsHack.h"
#include "modhacks/hacks/CustomShopSupportHack.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#if defined( _WIN32 )
#include <direct.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace
{
    int gChecks = 0;
    int gFailures = 0;

    void Check( bool condition, const char* expression, int line )
    {
        ++gChecks;
        if( !condition )
        {
            ++gFailures;
            std::printf( "FAIL line %d: %s\n", line, expression );
        }
    }

#define CHECK( expr ) Check( ( expr ), #expr, __LINE__ )

    std::string TempBase()
    {
        const char* tmp = std::getenv( "TMPDIR" );
        return tmp != NULL && tmp[ 0 ] != '\0' ? std::string( tmp )
                                                : std::string( "/tmp" );
    }

    std::string MakeTempDir()
    {
        std::string base = TempBase();
        if( !base.empty() && base[ base.size() - 1 ] == '/' )
        {
            base.erase( base.size() - 1 );
        }
#if defined( _WIN32 )
        const std::string path = base + "\\mml-shop-test";
        _mkdir( path.c_str() );
        return path;
#else
        std::string pattern = base + "/mml-shop-test-XXXXXX";
        std::vector< char > buffer( pattern.begin(), pattern.end() );
        buffer.push_back( '\0' );
        char* result = mkdtemp( &buffer[ 0 ] );
        return result != NULL ? std::string( result ) : std::string();
#endif
    }

    void RemoveTree( const std::string& path )
    {
#if defined( _WIN32 )
        std::string command = "rmdir /s /q \"" + path + "\"";
        std::system( command.c_str() );
#else
        struct stat info;
        if( stat( path.c_str(), &info ) != 0 )
        {
            return;
        }
        if( S_ISDIR( info.st_mode ) )
        {
            DIR* dir = opendir( path.c_str() );
            if( dir != NULL )
            {
                struct dirent* item = NULL;
                while( ( item = readdir( dir ) ) != NULL )
                {
                    const std::string name( item->d_name );
                    if( name == "." || name == ".." )
                    {
                        continue;
                    }
                    RemoveTree( path + "/" + name );
                }
                closedir( dir );
            }
            rmdir( path.c_str() );
        }
        else
        {
            remove( path.c_str() );
        }
#endif
    }

    bool MakeDirs( const std::string& root, const std::string& relative )
    {
        std::string current = root;
        std::size_t position = 0;
        while( position < relative.size() )
        {
            const std::size_t slash = relative.find( '/', position );
            const std::string part = slash == std::string::npos
                ? relative.substr( position )
                : relative.substr( position, slash - position );
            if( !part.empty() )
            {
                current += "/" + part;
#if defined( _WIN32 )
                _mkdir( current.c_str() );
#else
                mkdir( current.c_str(), 0700 );
#endif
            }
            if( slash == std::string::npos )
            {
                break;
            }
            position = slash + 1;
        }
        return true;
    }

    struct ArchiveFile
    {
        std::string name;
        std::string content;
    };

    class LspaWriter
    {
    public:
        LspaWriter() : m_Data() {}

        bool Write( const std::string& path,
                    const std::vector< ArchiveFile >& files )
        {
            m_Data.clear();
            AppendBytes( "LSPA", 4 );
            AppendU32( 5 );
            AppendU32( 0 );
            AppendU16( 0 );
            AppendU16( 512 );
            PadTo( 512 );

            AppendU16( 0 );
            AppendName( "" );
            AppendU16( static_cast< unsigned short >( files.size() ) );

            std::vector< std::size_t > sizePositions;
            std::vector< std::size_t > offsetPositions;
            for( std::size_t i = 0; i < files.size(); ++i )
            {
                AppendU16( 0 );
                PadTo( 512 );
                AppendU16( 0 );
                AppendName( files[ i ].name );
                sizePositions.push_back( m_Data.size() );
                AppendU64( 0 );
                offsetPositions.push_back( m_Data.size() );
                AppendU64( 0 );
                PadTo( 512 );
            }
            PadTo( 512 );

            for( std::size_t i = 0; i < files.size(); ++i )
            {
                const std::size_t offset = m_Data.size();
                AppendBytes( files[ i ].content.data(),
                             files[ i ].content.size() );
                PadTo( 512 );
                PatchU64( sizePositions[ i ],
                          static_cast< unsigned long long >(
                              files[ i ].content.size() ) );
                PatchU64( offsetPositions[ i ],
                          static_cast< unsigned long long >( offset ) );
            }

            std::ofstream out( path.c_str(),
                               std::ios::out | std::ios::binary );
            if( !out.is_open() )
            {
                return false;
            }
            if( !m_Data.empty() )
            {
                out.write( reinterpret_cast< const char* >( &m_Data[ 0 ] ),
                           static_cast< std::streamsize >( m_Data.size() ) );
            }
            return out.good();
        }

    private:
        void AppendU16( unsigned short value )
        {
            unsigned char raw[ 2 ];
            raw[ 0 ] = static_cast< unsigned char >( value );
            raw[ 1 ] = static_cast< unsigned char >( value >> 8 );
            m_Data.insert( m_Data.end(), raw, raw + 2 );
        }

        void AppendU32( unsigned int value )
        {
            unsigned char raw[ 4 ];
            for( int i = 0; i < 4; ++i )
            {
                raw[ i ] = static_cast< unsigned char >( value >> ( i * 8 ) );
            }
            m_Data.insert( m_Data.end(), raw, raw + 4 );
        }

        void AppendU64( unsigned long long value )
        {
            AppendU32( static_cast< unsigned int >( value ) );
            AppendU32( static_cast< unsigned int >( value >> 32 ) );
        }

        void AppendName( const std::string& name )
        {
            for( std::size_t i = 0; i < 512; i += 2 )
            {
                unsigned short unit = 0;
                if( i / 2 < name.size() )
                {
                    unit = static_cast< unsigned char >( name[ i / 2 ] );
                }
                AppendU16( unit );
            }
        }

        void AppendBytes( const void* data, std::size_t size )
        {
            const unsigned char* bytes =
                static_cast< const unsigned char* >( data );
            m_Data.insert( m_Data.end(), bytes, bytes + size );
        }

        void PadTo( std::size_t alignment )
        {
            while( ( m_Data.size() % alignment ) != 0 )
            {
                m_Data.push_back( 0 );
            }
        }

        void PatchU64( std::size_t offset, unsigned long long value )
        {
            for( int i = 0; i < 8; ++i )
            {
                m_Data[ offset + i ] =
                    static_cast< unsigned char >( value >> ( i * 8 ) );
            }
        }

        std::vector< unsigned char > m_Data;
    };

    const char* const kShopXml =
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
        "<CustomShopSupport>\n"
        "  <CarShop Level=\"1\" Character=\"reward_snake\" "
        "Conversation=\"\" />\n"
        "  <PhoneBooth Drawable=\"phone2_icon\" HideLocked=\"true\">\n"
        "    <Selector Level=\"1\" Locator=\"Z1p1\"/>\n"
        "    <Selector Level=\"1\" Locator=\"Z1p2\"/>\n"
        "    <FreeItems>\n"
        "      <Car Path=\"art/cars/custom_v.p3d\" RepairCost=\"25\">"
        "custom_v</Car>\n"
        "      <Car>free_v</Car>\n"
        "    </FreeItems>\n"
        "    <IncludedItems><Car>included_v</Car></IncludedItems>\n"
        "    <ExcludedItems><Car>apu_v</Car></ExcludedItems>\n"
        "  </PhoneBooth>\n"
        "  <PhoneBooth HideLocked=\"false\">\n"
        "    <Selector Level=\"1\"/>\n"
        "    <ExcludedItems><Car>excluded_v</Car></ExcludedItems>\n"
        "  </PhoneBooth>\n"
        "  <SkinShop Drawable=\"outfit_h\" HideLocked=\"true\">\n"
        "    <Selector Level=\"1\" Locator=\"free_skin\"/>\n"
        "    <IncludedItems/>\n"
        "    <FreeItems>\n"
        "      <!-- main character -->\n"
        "      <Skin>bart</Skin>\n"
        "      <Skin Path=\"art\\chars\\custom_m.p3d\">customskin</Skin>\n"
        "      <Skin>h_fat</Skin>\n"
        "    </FreeItems>\n"
        "    <ExcludedItems><Skin>apu</Skin></ExcludedItems>\n"
        "    <Whitelist><Skin>legacy_inc</Skin></Whitelist>\n"
        "    <Blacklist><Skin>legacy_exc</Skin></Blacklist>\n"
        "  </SkinShop>\n"
        "  <SkinShop Drawable=\"dice\">\n"
        "    <Selector Level=\"2\"/>\n"
        "    <FreeItems><Skin>h_scuzzy</Skin></FreeItems>\n"
        "  </SkinShop>\n"
        "</CustomShopSupport>\n";

    bool HasItem( const std::vector< CustomShopSupportHack::ShopItem >& items,
                  const char* name )
    {
        for( std::size_t i = 0; i < items.size(); ++i )
        {
            if( items[ i ].name == name )
            {
                return true;
            }
        }
        return false;
    }

    const CustomShopSupportHack::ShopItem* FindItem(
        const std::vector< CustomShopSupportHack::ShopItem >& items,
        const char* name )
    {
        for( std::size_t i = 0; i < items.size(); ++i )
        {
            if( items[ i ].name == name )
            {
                return &items[ i ];
            }
        }
        return NULL;
    }
}

int main()
{
    const std::string dir = MakeTempDir();
    CHECK( !dir.empty() );
    if( dir.empty() )
    {
        std::printf( "%d checks, %d failures\n", gChecks, gFailures );
        return 1;
    }
    const std::string modsDir = dir + "/mods";
    MakeDirs( dir, "mods" );

    LspaWriter writer;
    std::vector< ArchiveFile > files;
    files.push_back( ArchiveFile{
        "Meta.ini",
        "[Miscellaneous]\nTitle=Shop Test\nInternalName=shop_test\n"
        "RequiredHack=CustomShopSupport\n" } );
    files.push_back( ArchiveFile{ "CustomShopSupport.xml", kShopXml } );
    CHECK( writer.Write( modsDir + "/shop.lmlm", files ) );

    MobileModLoader::ModManager& manager =
        MobileModLoader::ModManager::GetInstance();
    manager.SetModsDirectory( modsDir );
    CHECK( manager.LoadModSettings( dir + "/ModLoader.ini" ) );
    CHECK( manager.Refresh() );
    CHECK( manager.SetModEnabled( "shop.lmlm", true ) );
    CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
        ModHackIds::CustomShopSupport ) );
    MobileModLoader::ModContentRegistry& registry =
        MobileModLoader::ModContentRegistry::GetInstance();
    registry.RefreshIfNeeded( manager );

    // CarShop fallback/legacy behavior stays intact.
    CustomShopSupportHack::CarShopConfig car;
    CHECK( CustomShopSupportHack::GetCarShopConfig( 0, "reward_snake", car ) );
    CHECK( car.hasCharacter );
    CHECK( car.character == "reward_snake" );
    CHECK( car.hasConversation );
    CHECK( car.conversation.empty() );
    CHECK( !CustomShopSupportHack::GetCarShopConfig( 6, NULL, car ) );

    // Exact SkinShop selector.
    CustomShopSupportHack::SkinShopConfig skin;
    CHECK( CustomShopSupportHack::GetSkinShopConfig( 0, "FREE_SKIN", skin ) );
    CHECK( skin.hasDrawable );
    CHECK( skin.drawable == "outfit_h" );
    CHECK( skin.hasHideLocked );
    CHECK( skin.hideLocked );
    CHECK( skin.hasIncludedItems );
    CHECK( skin.freeItems.size() == static_cast< std::size_t >( 3 ) );
    CHECK( HasItem( skin.freeItems, "bart" ) );
    CHECK( HasItem( skin.freeItems, "customskin" ) );
    CHECK( HasItem( skin.freeItems, "h_fat" ) );
    CHECK( HasItem( skin.excludedItems, "apu" ) );
    CHECK( HasItem( skin.includedItems, "legacy_inc" ) );
    CHECK( HasItem( skin.excludedItems, "legacy_exc" ) );
    const CustomShopSupportHack::ShopItem* customSkin =
        FindItem( skin.freeItems, "customskin" );
    CHECK( customSkin != NULL );
    if( customSkin != NULL )
    {
        CHECK( customSkin->hasPath );
        CHECK( customSkin->path == "art\\chars\\custom_m.p3d" );
        CHECK( CustomShopSupportHack::GetSkinShopItemModelPath( *customSkin ) ==
               "art\\chars\\custom_m.p3d" );
    }
    const CustomShopSupportHack::ShopItem* fatSkin =
        FindItem( skin.freeItems, "h_fat" );
    CHECK( fatSkin != NULL );
    if( fatSkin != NULL )
    {
        CHECK( !fatSkin->hasPath );
        CHECK( CustomShopSupportHack::GetSkinShopItemModelPath( *fatSkin ) ==
               "art\\chars\\h_fat_m.p3d" );
    }
    const CustomShopSupportHack::ShopItem longSkinTemplate =
        CustomShopSupportHack::ShopItem();
    // Default skin path truncates to the engine's 6-character convention.
    CustomShopSupportHack::ShopItem longNameSkin = longSkinTemplate;
    longNameSkin.name = "fattony";
    CHECK( CustomShopSupportHack::GetSkinShopItemModelPath( longNameSkin ) ==
           "art\\chars\\fatton_m.p3d" );

    // Level-only selector matches any locator on its level.
    CHECK( !CustomShopSupportHack::GetSkinShopConfig( 0, "other_locator",
                                                      skin ) );
    CHECK( CustomShopSupportHack::GetSkinShopConfig( 1, "other_locator",
                                                     skin ) );
    CHECK( skin.hasDrawable );
    CHECK( skin.drawable == "dice" );
    CHECK( skin.freeItems.size() == static_cast< std::size_t >( 1 ) );
    CHECK( HasItem( skin.freeItems, "h_scuzzy" ) );
    CHECK( !CustomShopSupportHack::GetSkinShopConfig( 2, "free_skin", skin ) );

    // Active SkinShop is scoped by level and clearable.
    CustomShopSupportHack::SetActiveSkinShop( 0, "free_skin" );
    CHECK( CustomShopSupportHack::GetActiveSkinShopConfig( 0, skin ) );
    CHECK( HasItem( skin.freeItems, "bart" ) );
    CHECK( !CustomShopSupportHack::GetActiveSkinShopConfig( 1, skin ) );
    CustomShopSupportHack::ClearActiveSkinShop();
    CHECK( !CustomShopSupportHack::GetActiveSkinShopConfig( 0, skin ) );

    // PhoneBooth exact selector plus level-only generic block are merged.
    CustomShopSupportHack::PhoneBoothConfig phone;
    CHECK( CustomShopSupportHack::GetPhoneBoothConfig( 0, "z1p1", phone ) );
    CHECK( phone.hasDrawable );
    CHECK( phone.drawable == "phone2_icon" );
    CHECK( phone.hasHideLocked );
    CHECK( phone.hideLocked );
    CHECK( phone.hasIncludedItems );
    CHECK( phone.freeItems.size() == static_cast< std::size_t >( 2 ) );
    CHECK( phone.includedItems.size() == static_cast< std::size_t >( 1 ) );
    CHECK( phone.excludedItems.size() == static_cast< std::size_t >( 2 ) );
    CHECK( HasItem( phone.freeItems, "custom_v" ) );
    CHECK( HasItem( phone.freeItems, "free_v" ) );
    CHECK( HasItem( phone.includedItems, "included_v" ) );
    CHECK( HasItem( phone.excludedItems, "apu_v" ) );
    CHECK( HasItem( phone.excludedItems, "excluded_v" ) );
    const CustomShopSupportHack::ShopItem* customCar =
        FindItem( phone.freeItems, "custom_v" );
    CHECK( customCar != NULL );
    if( customCar != NULL )
    {
        CHECK( customCar->hasPath );
        CHECK( customCar->path == "art\\cars\\custom_v.p3d" );
        CHECK( customCar->hasRepairCost );
        CHECK( customCar->repairCost == 25 );
        CHECK( CustomShopSupportHack::GetPhoneBoothItemModelPath(
                   *customCar ) == "art\\cars\\custom_v.p3d" );
    }
    const CustomShopSupportHack::ShopItem* freeCar =
        FindItem( phone.freeItems, "free_v" );
    CHECK( freeCar != NULL );
    if( freeCar != NULL )
    {
        CHECK( CustomShopSupportHack::GetPhoneBoothItemModelPath( *freeCar ) ==
               "art\\cars\\free_v.p3d" );
    }
    CHECK( CustomShopSupportHack::GetPhoneBoothConfig( 0, "Z1P2", phone ) );
    CHECK( phone.hasDrawable );
    CHECK( HasItem( phone.freeItems, "custom_v" ) );
    // A level-only selector matches every locator on that level; here only
    // the generic block applies.
    CHECK( CustomShopSupportHack::GetPhoneBoothConfig( 0, "Z9P9", phone ) );
    CHECK( !phone.hasDrawable );
    CHECK( !phone.hasIncludedItems );
    CHECK( HasItem( phone.excludedItems, "excluded_v" ) );
    CHECK( !HasItem( phone.excludedItems, "apu_v" ) );
    CHECK( !CustomShopSupportHack::GetPhoneBoothConfig( 1, "Z1P1", phone ) );

    CustomShopSupportHack::SetActivePhoneBooth( 0, "Z1P1" );
    CHECK( CustomShopSupportHack::GetActivePhoneBoothConfig( 0, phone ) );
    CHECK( HasItem( phone.excludedItems, "apu_v" ) );
    CHECK( !CustomShopSupportHack::GetActivePhoneBoothConfig( 1, phone ) );
    CustomShopSupportHack::ClearActivePhoneBooth();
    CHECK( !CustomShopSupportHack::GetActivePhoneBoothConfig( 0, phone ) );

    // Disabling the mod clears configuration through the content revision.
    CHECK( manager.SetModEnabled( "shop.lmlm", false ) );
    registry.RefreshIfNeeded( manager );
    CHECK( !CustomShopSupportHack::GetSkinShopConfig( 0, "free_skin", skin ) );
    CHECK( !CustomShopSupportHack::GetCarShopConfig( 0, "reward_snake", car ) );

    // CustomLimits: enabled mods contribute their own CustomLimits.ini;
    // capacity values merge with the largest requested value, bounds merge
    // in the documented direction and explicit blanks preserve the original
    // k-d Tree value.
    files.clear();
    files.push_back( ArchiveFile{
        "Meta.ini",
        "[Miscellaneous]\nTitle=Limits A\nInternalName=limits_a\n"
        "RequiredHack=CustomLimits\n" } );
    files.push_back( ArchiveFile{
        "CustomLimits.ini",
        "[Miscellaneous]\nDeletedEntityLimit=6000\n"
        "ActionButtonLimit=130\n"
        "[Heaps]\nTempSize=1.25\nLevelHUDNormalGameSize=3.5\n"
        "[TreeNodes]\nBoundsMinimumY=-300\nBoundsMaximumY=120\n"
        "DrawDistance=250\n"
        "[Missions]\nStageLimit=30\n" } );
    CHECK( writer.Write( modsDir + "/limits_a.lmlm", files ) );

    files.clear();
    files.push_back( ArchiveFile{
        "Meta.ini",
        "[Miscellaneous]\nTitle=Limits B\nInternalName=limits_b\n"
        "RequiredHack=CustomLimits\n" } );
    files.push_back( ArchiveFile{
        "CustomLimits.ini",
        "[Miscellaneous]\nDeletedEntityLimit=7000\n"
        "[Heaps]\nTempSize=2.0\n"
        "[TreeNodes]\nBoundsMinimumY=-400\nBoundsMaximumY=\n"
        "[Missions]\nStageLimit=20\n" } );
    CHECK( writer.Write( modsDir + "/limits_b.lmlm", files ) );

    CHECK( manager.Refresh() );
    CHECK( manager.SetModEnabled( "limits_a.lmlm", true ) );
    CHECK( manager.SetModEnabled( "limits_b.lmlm", true ) );
    registry.RefreshIfNeeded( manager );

    CHECK( CustomLimitsHack::GetLimit(
        "Miscellaneous", "DeletedEntityLimit", 5000, 1, 200000 ) == 7000 );
    CHECK( CustomLimitsHack::GetLimit(
        "Miscellaneous", "ActionButtonLimit", 128, 8, 4096 ) == 130 );
    CHECK( CustomLimitsHack::GetLimit(
        "Miscellaneous", "MissingKey", 42, 0, 100 ) == 42 );
    CHECK( CustomLimitsHack::GetLimit(
        "Missions", "StageLimit", 25, 1, 1024 ) == 30 );
    CHECK( CustomLimitsHack::GetLimit(
        "TreeNodes", "DrawDistance", 200, 10, 10000 ) == 250 );
    CHECK( CustomLimitsHack::GetLimit( "Roads", "RoadLimit",
                                       150, 1, 4000 ) == 150 );
    CHECK( CustomLimitsHack::GetLimitFloat(
        "Heaps", "TempSize", 1.0f, 0.05f, 64.0f ) == 2.0f );
    CHECK( CustomLimitsHack::GetLimitFloat(
        "Heaps", "LevelHUDNormalGameSize", 2.5f, 0.1f, 64.0f ) == 3.5f );
    CHECK( CustomLimitsHack::GetLimitFloat(
        "Heaps", "MissingFloat", 1.5f, 0.05f, 64.0f ) == 1.5f );

    int optionalValue = 0;
    bool useOriginalValue = false;
    CHECK( CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "BoundsMinimumY", -200, -100000, 100000, true,
        optionalValue, useOriginalValue ) );
    CHECK( optionalValue == -400 );
    CHECK( !useOriginalValue );
    CHECK( CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "BoundsMaximumY", 100, -100000, 100000, false,
        optionalValue, useOriginalValue ) );
    CHECK( optionalValue == 120 );
    CHECK( !useOriginalValue );
    CHECK( !CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "MissingBound", 100, -100000, 100000, false,
        optionalValue, useOriginalValue ) );
    CHECK( optionalValue == 100 );
    CHECK( !useOriginalValue );

    // Only mod B: numeric minimum still applies, blank maximum requests the
    // k-d Tree value instead of the default 100.
    CHECK( manager.SetModEnabled( "limits_a.lmlm", false ) );
    registry.RefreshIfNeeded( manager );
    CHECK( CustomLimitsHack::GetLimit(
        "Miscellaneous", "DeletedEntityLimit", 5000, 1, 200000 ) == 7000 );
    CHECK( CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "BoundsMinimumY", -200, -100000, 100000, true,
        optionalValue, useOriginalValue ) );
    CHECK( optionalValue == -400 );
    CHECK( !useOriginalValue );
    CHECK( CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "BoundsMaximumY", 100, -100000, 100000, false,
        optionalValue, useOriginalValue ) );
    CHECK( useOriginalValue );
    CHECK( CustomLimitsHack::GetLimit(
        "TreeNodes", "DrawDistance", 200, 10, 10000 ) == 200 );

    CHECK( manager.SetModEnabled( "limits_b.lmlm", false ) );
    registry.RefreshIfNeeded( manager );
    CHECK( CustomLimitsHack::GetLimit(
        "Miscellaneous", "DeletedEntityLimit", 5000, 1, 200000 ) == 5000 );
    CHECK( !CustomLimitsHack::GetOptionalLimit(
        "TreeNodes", "BoundsMaximumY", 100, -100000, 100000, false,
        optionalValue, useOriginalValue ) );

    // Optional smoke test against the real Character Swap Plus Plus archive
    // when MML_CHARACTER_SWAP_DIR points to the directory containing it.
    const char* realDir = std::getenv( "MML_CHARACTER_SWAP_DIR" );
    if( realDir != NULL && realDir[ 0 ] != '\0' )
    {
        manager.SetModsDirectory( realDir );
        CHECK( manager.Refresh() );
        const MobileModLoader::ModInfo* swapInfo = NULL;
        for( std::size_t i = 0; i < manager.GetMods().size(); ++i )
        {
            if( manager.GetMods()[ i ].metadata.internalName == "m_chrswap3" )
            {
                swapInfo = &manager.GetMods()[ i ];
                break;
            }
        }
        CHECK( swapInfo != NULL );
        if( swapInfo != NULL )
        {
            CHECK( manager.SetModEnabled( swapInfo->fileName, true ) );
            CHECK( MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomShopSupport ) );
            registry.RefreshIfNeeded( manager );
            for( int level = 0; level < 7; ++level )
            {
                CustomShopSupportHack::SkinShopConfig swapSkin;
                CHECK( CustomShopSupportHack::GetSkinShopConfig(
                    level, "free_skin", swapSkin ) );
                CHECK( swapSkin.hasDrawable );
                CHECK( swapSkin.drawable == "outfit_h" );
                CHECK( swapSkin.hasIncludedItems );
                CHECK( swapSkin.freeItems.size() ==
                       static_cast< std::size_t >( 119 ) );
                CHECK( HasItem( swapSkin.freeItems, "annie" ) );
                CHECK( HasItem( swapSkin.freeItems, "fattony" ) );
                CHECK( HasItem( swapSkin.freeItems, "scratc" ) );
                CHECK( HasItem( swapSkin.freeItems, "ssbob" ) );
            }
            CustomShopSupportHack::SetActiveSkinShop( 0, "free_skin" );
            CustomShopSupportHack::SkinShopConfig activeSwap;
            CHECK( CustomShopSupportHack::GetActiveSkinShopConfig(
                0, activeSwap ) );
            CHECK( activeSwap.freeItems.size() ==
                   static_cast< std::size_t >( 119 ) );
            CustomShopSupportHack::ClearActiveSkinShop();
            CHECK( manager.SetModEnabled( swapInfo->fileName, false ) );
        }
    }

    manager.SetModsDirectory( std::string() );
    RemoveTree( dir );

    std::printf( "%d checks, %d failures\n", gChecks, gFailures );
    return gFailures == 0 ? 0 : 1;
}
