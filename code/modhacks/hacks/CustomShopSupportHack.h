#ifndef MODHACKS_CUSTOMSHOPSUPPORTHACK_H
#define MODHACKS_CUSTOMSHOPSUPPORTHACK_H

//=============================================================================
// CustomShopSupport / CustomCarShopSupport (legacy alias).
//
// Car shop support reads <CarShop Level="1" Character="reward_foo"
// Conversation="bar" /> from CustomShopSupport.xml and the legacy
// [Level1] Character= / Conversation= pairs from CustomCarShopSupport.ini.
// A blank Conversation disables the haggle dialogue for that shop.
//
// PhoneBooth and SkinShop support read blocks with a Drawable, one or more
// <Selector Level="n" Locator="..." /> entries and <FreeItems>,
// <IncludedItems> and <ExcludedItems> lists. Whitelist/Blacklist are accepted
// as legacy aliases of IncludedItems/ExcludedItems. The active shop is chosen
// by the phone/PurchaseSkin locator while its menu is being opened.
//=============================================================================

#include <string>
#include <vector>

class CustomShopSupportHack
{
public:
    struct CarShopConfig
    {
        CarShopConfig()
            : hasCharacter( false ), hasConversation( false )
        {
        }

        bool hasCharacter;
        std::string character;
        bool hasConversation;
        std::string conversation;
    };

    struct ShopItem
    {
        ShopItem()
            : hasPath( false ), hasRepairCost( false ), repairCost( 10 )
        {
        }

        bool hasPath;
        std::string name;
        std::string path;
        bool hasRepairCost;
        int repairCost;
    };

    struct ShopSelector
    {
        ShopSelector() : levelIndex( -1 ) {}

        // -1 matches every level.
        int levelIndex;
        // Empty matches every locator on the selected level.
        std::string locator;
    };

    struct SkinShopConfig
    {
        SkinShopConfig()
            : hasDrawable( false ), hasHideLocked( false ), hideLocked( false ),
              hasIncludedItems( false )
        {
        }

        bool hasDrawable;
        std::string drawable;
        bool hasHideLocked;
        bool hideLocked;
        // True when an IncludedItems/Whitelist element was present, even if
        // empty. In that case the base shop catalogue is filtered to the
        // listed entries (an empty list excludes the whole base catalogue).
        bool hasIncludedItems;
        std::vector< ShopSelector > selectors;
        std::vector< ShopItem > freeItems;
        std::vector< ShopItem > includedItems;
        std::vector< ShopItem > excludedItems;
    };

    struct PhoneBoothConfig
    {
        PhoneBoothConfig()
            : hasDrawable( false ), hasHideLocked( false ), hideLocked( false ),
              hasIncludedItems( false )
        {
        }

        bool hasDrawable;
        std::string drawable;
        bool hasHideLocked;
        bool hideLocked;
        // True when IncludedItems/Whitelist was present (possibly empty):
        // base Reward Cars are restricted to the listed names.
        bool hasIncludedItems;
        std::vector< ShopSelector > selectors;
        std::vector< ShopItem > freeItems;
        std::vector< ShopItem > includedItems;
        std::vector< ShopItem > excludedItems;
    };

    // Resolves the CarShop entry for `levelIndex` whose Character matches the
    // shop's locator/joint name when possible, falling back to the first
    // entry configured for that level. Returns false when the hack is not
    // requested or no entry exists for the level.
    static bool GetCarShopConfig( int levelIndex, const char* jointName,
                                  CarShopConfig& out );

    // Resolves and merges every SkinShop block matching `levelIndex` and the
    // PurchaseSkin locator name (case-insensitive). A block without selectors
    // is a fallback for every level/locator.
    static bool GetSkinShopConfig( int levelIndex, const char* locatorName,
                                   SkinShopConfig& out );

    // Same for PhoneBooth blocks matched by the SummonVehiclePhone locator.
    static bool GetPhoneBoothConfig( int levelIndex, const char* locatorName,
                                     PhoneBoothConfig& out );

    // Builds the model file used by a shop entry. Custom <Skin Path>/<Car Path>
    // values win; otherwise the launcher defaults are used (skins truncate
    // the model name to the engine's 6-character convention and append
    // "_m.p3d"; cars use art\cars\CARNAME.p3d).
    static std::string GetSkinShopItemModelPath( const ShopItem& item );
    static std::string GetPhoneBoothItemModelPath( const ShopItem& item );

    // Active shops selected by the PurchaseSkin / SummonVehiclePhone
    // locators. Menus query these while opening and clear them on exit.
    static void SetActiveSkinShop( int levelIndex, const char* locatorName );
    static bool GetActiveSkinShopConfig( int levelIndex, SkinShopConfig& out );
    static void ClearActiveSkinShop();

    static void SetActivePhoneBooth( int levelIndex, const char* locatorName );
    static bool GetActivePhoneBoothConfig( int levelIndex,
                                           PhoneBoothConfig& out );
    static void ClearActivePhoneBooth();
};

#endif // MODHACKS_CUSTOMSHOPSUPPORTHACK_H
