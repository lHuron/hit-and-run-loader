#include <modhacks/hacks/CustomShopSupportHack.h>

#include <modhacks/ModHack.h>
#include <MobileModLoader.h>
#include <ModHackIds.h>

#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace
{
    const int kLevelCount = 7;
    const std::size_t kMaxShopPathLength = 63;

    struct Entry
    {
        Entry()
            : hasCharacter( false ), hasConversation( false )
        {
        }

        bool hasCharacter;
        std::string character;
        bool hasConversation;
        std::string conversation;
    };

    struct Config
    {
        std::vector< Entry > xml[ kLevelCount ];
        std::vector< Entry > legacy[ kLevelCount ];
        std::vector< CustomShopSupportHack::SkinShopConfig > skinShops;
        std::vector< CustomShopSupportHack::PhoneBoothConfig > phoneBooths;
    };

    std::mutex sMutex;
    unsigned long long sRevision = ~0ull;
    Config sConfig;

    struct ActiveSkinShop
    {
        ActiveSkinShop() : hasConfig( false ), level( -1 ) {}

        bool hasConfig;
        int level;
        CustomShopSupportHack::SkinShopConfig config;
    };

    struct ActivePhoneBooth
    {
        ActivePhoneBooth() : hasConfig( false ), level( -1 ) {}

        bool hasConfig;
        int level;
        CustomShopSupportHack::PhoneBoothConfig config;
    };

    std::mutex sActiveMutex;
    ActiveSkinShop sActiveSkinShop;
    ActivePhoneBooth sActivePhoneBooth;

    void Trim( std::string& text )
    {
        std::size_t begin = 0;
        while( begin < text.size() &&
               ( text[ begin ] == ' ' || text[ begin ] == '\t' ||
                 text[ begin ] == '\r' || text[ begin ] == '\n' ) )
        {
            ++begin;
        }
        std::size_t end = text.size();
        while( end > begin &&
               ( text[ end - 1 ] == ' ' || text[ end - 1 ] == '\t' ||
                 text[ end - 1 ] == '\r' || text[ end - 1 ] == '\n' ) )
        {
            --end;
        }
        text = text.substr( begin, end - begin );
    }

    bool ParseLevel( const std::string& raw, int& levelIndex )
    {
        std::string text = raw;
        Trim( text );
        char* end = NULL;
        const long level = std::strtol( text.c_str(), &end, 10 );
        if( end == text.c_str() || *end != '\0' ||
            level < 1 || level > kLevelCount )
        {
            return false;
        }
        levelIndex = static_cast< int >( level ) - 1;
        return true;
    }

    bool ParseLevelSection( const std::string& section, int& levelIndex )
    {
        const std::string lower = ModHack::ToLower( section );
        if( lower.compare( 0, 5, "level" ) != 0 || lower.size() <= 5 )
        {
            return false;
        }
        return ParseLevel( lower.substr( 5 ), levelIndex );
    }

    bool EqualsName( const std::string& a, const char* b )
    {
        return b != NULL && ModHack::EqualsCaseInsensitive( a, b );
    }

    const Entry* FindMatchingEntry( const std::vector< Entry >& entries,
                                    const char* jointName )
    {
        if( jointName == NULL || jointName[ 0 ] == '\0' )
        {
            return NULL;
        }
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            if( entries[ i ].hasCharacter &&
                EqualsName( entries[ i ].character, jointName ) )
            {
                return &entries[ i ];
            }
        }
        return NULL;
    }

    void CopyEntry( const Entry& entry,
                    CustomShopSupportHack::CarShopConfig& out )
    {
        out.hasCharacter = entry.hasCharacter;
        out.character = entry.character;
        out.hasConversation = entry.hasConversation;
        out.conversation = entry.conversation;
    }

    std::string NormalizeItemPath( const std::string& raw )
    {
        std::string value;
        value.reserve( raw.size() );
        char previous = '\0';
        for( std::size_t i = 0; i < raw.size(); ++i )
        {
            char c = raw[ i ];
            if( c == '/' )
            {
                c = '\\';
            }
            if( c == '\\' && previous == '\\' )
            {
                continue;
            }
            value.push_back( c );
            previous = c;
        }
        if( value.size() > kMaxShopPathLength )
        {
            value.erase( kMaxShopPathLength );
        }
        return value;
    }

    bool ParseDrawable( const ModHack::XmlTag& tag, bool& hasDrawable,
                        std::string& drawable )
    {
        std::string value;
        if( !ModHack::GetXmlAttribute( tag, "Drawable", value ) )
        {
            return false;
        }
        Trim( value );
        if( value.empty() || ModHack::EqualsCaseInsensitive( value, "NULL" ) )
        {
            return false;
        }
        hasDrawable = true;
        drawable = value;
        return true;
    }

    bool ParseHideLocked( const ModHack::XmlTag& tag, bool& hasValue,
                          bool& value )
    {
        std::string raw;
        if( !ModHack::GetXmlAttribute( tag, "HideLocked", raw ) )
        {
            return false;
        }
        bool parsed = false;
        if( !ModHack::ParseXmlBool( raw, parsed ) )
        {
            return false;
        }
        hasValue = true;
        value = parsed;
        return true;
    }

    void AddItem( CustomShopSupportHack::SkinShopConfig& shop, int list,
                  const CustomShopSupportHack::ShopItem& item )
    {
        if( item.name.empty() )
        {
            return;
        }
        if( list == 1 )
        {
            shop.freeItems.push_back( item );
        }
        else if( list == 2 )
        {
            shop.includedItems.push_back( item );
        }
        else if( list == 3 )
        {
            shop.excludedItems.push_back( item );
        }
    }

    void AddItem( CustomShopSupportHack::PhoneBoothConfig& shop, int list,
                  const CustomShopSupportHack::ShopItem& item )
    {
        if( item.name.empty() )
        {
            return;
        }
        if( list == 1 )
        {
            shop.freeItems.push_back( item );
        }
        else if( list == 2 )
        {
            shop.includedItems.push_back( item );
        }
        else if( list == 3 )
        {
            shop.excludedItems.push_back( item );
        }
    }

    int ListForTag( const std::string& name )
    {
        if( ModHack::EqualsCaseInsensitive( name, "FreeItems" ) )
        {
            return 1;
        }
        if( ModHack::EqualsCaseInsensitive( name, "IncludedItems" ) ||
            ModHack::EqualsCaseInsensitive( name, "Whitelist" ) )
        {
            return 2;
        }
        if( ModHack::EqualsCaseInsensitive( name, "ExcludedItems" ) ||
            ModHack::EqualsCaseInsensitive( name, "Blacklist" ) )
        {
            return 3;
        }
        return 0;
    }

    void ParseXml()
    {
        std::string xml;
        if( !MobileModLoader::GetHackFileText( "CustomShopSupport.xml", xml ) )
        {
            return;
        }

        // 0 = outside shops, 1 = SkinShop, 2 = PhoneBooth.
        int shopType = 0;
        CustomShopSupportHack::SkinShopConfig skinShop;
        CustomShopSupportHack::PhoneBoothConfig phoneBooth;
        int itemList = 0;
        bool inItem = false;
        CustomShopSupportHack::ShopItem item;
        std::string itemText;

        std::size_t pos = 0;
        ModHack::XmlTag tag;
        for( ;; )
        {
            const std::size_t nextOpen = xml.find( '<', pos );
            if( nextOpen == std::string::npos )
            {
                break;
            }
            if( inItem )
            {
                itemText += xml.substr( pos, nextOpen - pos );
            }
            if( !ModHack::NextXmlTag( xml, pos, tag ) )
            {
                break;
            }

            const std::string tagName = ModHack::ToLower( tag.name );

            if( tagName == "skinshop" || tagName == "phonebooth" )
            {
                if( tag.closing )
                {
                    if( shopType == 1 &&
                        ( !skinShop.selectors.empty() ||
                          !skinShop.freeItems.empty() ||
                          !skinShop.includedItems.empty() ||
                          !skinShop.excludedItems.empty() ) )
                    {
                        sConfig.skinShops.push_back( skinShop );
                    }
                    else if( shopType == 2 &&
                             ( !phoneBooth.selectors.empty() ||
                               !phoneBooth.freeItems.empty() ||
                               !phoneBooth.includedItems.empty() ||
                               !phoneBooth.excludedItems.empty() ) )
                    {
                        sConfig.phoneBooths.push_back( phoneBooth );
                    }
                    shopType = 0;
                    skinShop = CustomShopSupportHack::SkinShopConfig();
                    phoneBooth = CustomShopSupportHack::PhoneBoothConfig();
                    itemList = 0;
                    inItem = false;
                    itemText.clear();
                }
                else
                {
                    const bool isSkin = tagName == "skinshop";
                    shopType = isSkin ? 1 : 2;
                    skinShop = CustomShopSupportHack::SkinShopConfig();
                    phoneBooth = CustomShopSupportHack::PhoneBoothConfig();
                    itemList = 0;
                    inItem = false;
                    itemText.clear();
                    if( isSkin )
                    {
                        ParseDrawable( tag, skinShop.hasDrawable,
                                       skinShop.drawable );
                        ParseHideLocked( tag, skinShop.hasHideLocked,
                                         skinShop.hideLocked );
                    }
                    else
                    {
                        ParseDrawable( tag, phoneBooth.hasDrawable,
                                       phoneBooth.drawable );
                        ParseHideLocked( tag, phoneBooth.hasHideLocked,
                                         phoneBooth.hideLocked );
                    }
                    if( tag.selfClosing )
                    {
                        shopType = 0;
                    }
                }
                continue;
            }

            if( shopType == 0 )
            {
                if( tag.closing ||
                    !ModHack::EqualsCaseInsensitive( tag.name, "CarShop" ) )
                {
                    continue;
                }
                std::string value;
                int levelIndex = -1;
                if( !ModHack::GetXmlAttribute( tag, "Level", value ) ||
                    !ParseLevel( value, levelIndex ) )
                {
                    continue;
                }
                Entry entry;
                if( ModHack::GetXmlAttribute( tag, "Character", value ) )
                {
                    Trim( value );
                    if( !value.empty() )
                    {
                        entry.hasCharacter = true;
                        entry.character = value;
                    }
                }
                if( ModHack::GetXmlAttribute( tag, "Conversation", value ) )
                {
                    Trim( value );
                    entry.hasConversation = true;
                    entry.conversation = value;
                }
                sConfig.xml[ levelIndex ].push_back( entry );
                continue;
            }

            const bool skinMode = shopType == 1;
            const char* itemElementName = skinMode ? "Skin" : "Car";
            if( tag.closing )
            {
                if( ModHack::EqualsCaseInsensitive( tag.name, itemElementName ) )
                {
                    if( inItem )
                    {
                        Trim( itemText );
                        item.name = itemText;
                        if( skinMode )
                        {
                            AddItem( skinShop, itemList, item );
                        }
                        else
                        {
                            AddItem( phoneBooth, itemList, item );
                        }
                    }
                    inItem = false;
                    item = CustomShopSupportHack::ShopItem();
                    itemText.clear();
                }
                else if( ListForTag( tag.name ) != 0 )
                {
                    itemList = 0;
                }
                continue;
            }

            if( ModHack::EqualsCaseInsensitive( tag.name, "Selector" ) )
            {
                CustomShopSupportHack::ShopSelector selector;
                std::string levelText;
                if( ModHack::GetXmlAttribute( tag, "Level", levelText ) )
                {
                    int levelIndex = -1;
                    if( !ParseLevel( levelText, levelIndex ) )
                    {
                        continue;
                    }
                    selector.levelIndex = levelIndex;
                }
                std::string locator;
                if( ModHack::GetXmlAttribute( tag, "Locator", locator ) )
                {
                    Trim( locator );
                    selector.locator = locator;
                }
                if( skinMode )
                {
                    skinShop.selectors.push_back( selector );
                }
                else
                {
                    phoneBooth.selectors.push_back( selector );
                }
                continue;
            }

            const int list = ListForTag( tag.name );
            if( list != 0 )
            {
                if( list == 2 )
                {
                    if( skinMode )
                    {
                        skinShop.hasIncludedItems = true;
                    }
                    else
                    {
                        phoneBooth.hasIncludedItems = true;
                    }
                }
                itemList = tag.selfClosing ? 0 : list;
                continue;
            }

            if( ModHack::EqualsCaseInsensitive( tag.name, itemElementName ) )
            {
                inItem = true;
                item = CustomShopSupportHack::ShopItem();
                itemText.clear();
                std::string path;
                if( ModHack::GetXmlAttribute( tag, "Path", path ) )
                {
                    Trim( path );
                    if( !path.empty() )
                    {
                        item.hasPath = true;
                        item.path = NormalizeItemPath( path );
                    }
                }
                std::string repairCostText;
                if( ModHack::GetXmlAttribute( tag, "RepairCost",
                                              repairCostText ) )
                {
                    Trim( repairCostText );
                    char* end = NULL;
                    const long repairCost =
                        std::strtol( repairCostText.c_str(), &end, 10 );
                    if( end != repairCostText.c_str() && *end == '\0' &&
                        repairCost >= 0 && repairCost <= 1000000 )
                    {
                        item.hasRepairCost = true;
                        item.repairCost = static_cast< int >( repairCost );
                    }
                }
                if( tag.selfClosing )
                {
                    inItem = false;
                }
            }
        }
    }

    void ParseLegacy()
    {
        std::vector< MobileModLoader::ModHackEntry > entries;
        if( !MobileModLoader::GetHackEntries( "CustomCarShopSupport.ini",
                                               entries ) )
        {
            return;
        }
        unsigned int currentSection = ~0u;
        int currentLevel = -1;
        std::size_t currentEntry = 0;
        bool hasCurrentEntry = false;
        for( std::size_t i = 0; i < entries.size(); ++i )
        {
            const unsigned int section = entries[ i ].sectionIndex;
            if( section != currentSection )
            {
                currentSection = section;
                currentLevel = -1;
                hasCurrentEntry = false;
                currentEntry = 0;
                ParseLevelSection( entries[ i ].section, currentLevel );
            }
            if( currentLevel < 0 || currentLevel >= kLevelCount )
            {
                continue;
            }
            const std::string key = ModHack::ToLower( entries[ i ].key );
            std::vector< Entry >& levelEntries = sConfig.legacy[ currentLevel ];
            if( key == "character" )
            {
                Entry entry;
                std::string value = entries[ i ].value;
                Trim( value );
                if( !value.empty() )
                {
                    entry.hasCharacter = true;
                    entry.character = value;
                }
                levelEntries.push_back( entry );
                currentEntry = levelEntries.size() - 1;
                hasCurrentEntry = true;
            }
            else if( key == "conversation" )
            {
                if( !hasCurrentEntry || levelEntries.empty() )
                {
                    levelEntries.push_back( Entry() );
                    currentEntry = levelEntries.size() - 1;
                    hasCurrentEntry = true;
                }
                std::string value = entries[ i ].value;
                Trim( value );
                levelEntries[ currentEntry ].hasConversation = true;
                levelEntries[ currentEntry ].conversation = value;
            }
        }
    }

    void ReloadIfNeeded()
    {
        const unsigned long long revision =
            MobileModLoader::GetModContentRevision();
        if( revision == sRevision )
        {
            return;
        }
        sRevision = revision;
        sConfig = Config();

        if( !MobileModLoader::IsHackRequestedByEnabledMod(
                ModHackIds::CustomShopSupport ) )
        {
            return;
        }
        ParseXml();
        ParseLegacy();
    }

    // -1 when no selector matches. Higher values are more specific:
    // 3 = level + locator, 2 = level only, 1 = locator only, 0 = generic.
    int SelectorMatchScore( const CustomShopSupportHack::ShopSelector& selector,
                            int levelIndex, const char* locatorName )
    {
        if( selector.levelIndex >= 0 && selector.levelIndex != levelIndex )
        {
            return -1;
        }
        if( !selector.locator.empty() )
        {
            if( locatorName == NULL || locatorName[ 0 ] == '\0' ||
                !ModHack::EqualsCaseInsensitive( selector.locator,
                                                 locatorName ) )
            {
                return -1;
            }
        }
        if( selector.levelIndex >= 0 && !selector.locator.empty() )
        {
            return 3;
        }
        if( selector.levelIndex >= 0 )
        {
            return 2;
        }
        if( !selector.locator.empty() )
        {
            return 1;
        }
        return 0;
    }

    int ShopMatchScore( const std::vector< CustomShopSupportHack::ShopSelector >&
                            selectors,
                        int levelIndex, const char* locatorName )
    {
        if( selectors.empty() )
        {
            return 0;
        }
        int best = -1;
        for( std::size_t i = 0; i < selectors.size(); ++i )
        {
            const int score =
                SelectorMatchScore( selectors[ i ], levelIndex, locatorName );
            if( score > best )
            {
                best = score;
            }
        }
        return best;
    }

    void AppendShopItems(
        std::vector< CustomShopSupportHack::ShopItem >& out,
        const std::vector< CustomShopSupportHack::ShopItem >& in )
    {
        out.insert( out.end(), in.begin(), in.end() );
    }

    bool ResolveSkinShop( int levelIndex, const char* locatorName,
                          CustomShopSupportHack::SkinShopConfig& out )
    {
        out = CustomShopSupportHack::SkinShopConfig();
        bool matched = false;
        int bestScore = -1;
        std::vector< CustomShopSupportHack::SkinShopConfig > matches;
        for( std::size_t i = 0; i < sConfig.skinShops.size(); ++i )
        {
            const int score = ShopMatchScore( sConfig.skinShops[ i ].selectors,
                                              levelIndex, locatorName );
            if( score < 0 )
            {
                continue;
            }
            matches.push_back( sConfig.skinShops[ i ] );
            matched = true;
            if( score >= bestScore )
            {
                bestScore = score;
                if( sConfig.skinShops[ i ].hasDrawable )
                {
                    out.hasDrawable = true;
                    out.drawable = sConfig.skinShops[ i ].drawable;
                }
                if( sConfig.skinShops[ i ].hasHideLocked )
                {
                    out.hasHideLocked = true;
                    out.hideLocked = sConfig.skinShops[ i ].hideLocked;
                }
            }
        }
        for( std::size_t i = 0; i < matches.size(); ++i )
        {
            if( matches[ i ].hasIncludedItems )
            {
                out.hasIncludedItems = true;
            }
            AppendShopItems( out.freeItems, matches[ i ].freeItems );
            AppendShopItems( out.includedItems, matches[ i ].includedItems );
            AppendShopItems( out.excludedItems, matches[ i ].excludedItems );
            if( i == 0 )
            {
                out.selectors = matches[ i ].selectors;
            }
        }
        return matched;
    }

    bool ResolvePhoneBooth( int levelIndex, const char* locatorName,
                            CustomShopSupportHack::PhoneBoothConfig& out )
    {
        out = CustomShopSupportHack::PhoneBoothConfig();
        bool matched = false;
        int bestScore = -1;
        std::vector< CustomShopSupportHack::PhoneBoothConfig > matches;
        for( std::size_t i = 0; i < sConfig.phoneBooths.size(); ++i )
        {
            const int score = ShopMatchScore( sConfig.phoneBooths[ i ].selectors,
                                              levelIndex, locatorName );
            if( score < 0 )
            {
                continue;
            }
            matches.push_back( sConfig.phoneBooths[ i ] );
            matched = true;
            if( score >= bestScore )
            {
                bestScore = score;
                if( sConfig.phoneBooths[ i ].hasDrawable )
                {
                    out.hasDrawable = true;
                    out.drawable = sConfig.phoneBooths[ i ].drawable;
                }
                if( sConfig.phoneBooths[ i ].hasHideLocked )
                {
                    out.hasHideLocked = true;
                    out.hideLocked = sConfig.phoneBooths[ i ].hideLocked;
                }
            }
        }
        for( std::size_t i = 0; i < matches.size(); ++i )
        {
            if( matches[ i ].hasIncludedItems )
            {
                out.hasIncludedItems = true;
            }
            AppendShopItems( out.freeItems, matches[ i ].freeItems );
            AppendShopItems( out.includedItems, matches[ i ].includedItems );
            AppendShopItems( out.excludedItems, matches[ i ].excludedItems );
            if( i == 0 )
            {
                out.selectors = matches[ i ].selectors;
            }
        }
        return matched;
    }
}

bool CustomShopSupportHack::GetCarShopConfig( int levelIndex,
                                              const char* jointName,
                                              CarShopConfig& out )
{
    out = CarShopConfig();
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return false;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomShopSupport ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();

    const std::vector< Entry >& xml = sConfig.xml[ levelIndex ];
    const std::vector< Entry >& legacy = sConfig.legacy[ levelIndex ];
    const Entry* matched = FindMatchingEntry( xml, jointName );
    if( matched == NULL )
    {
        matched = FindMatchingEntry( legacy, jointName );
    }
    if( matched != NULL )
    {
        CopyEntry( *matched, out );
        return true;
    }
    if( !xml.empty() )
    {
        CopyEntry( xml[ 0 ], out );
        return true;
    }
    if( !legacy.empty() )
    {
        CopyEntry( legacy[ 0 ], out );
        return true;
    }
    return false;
}

bool CustomShopSupportHack::GetSkinShopConfig( int levelIndex,
                                               const char* locatorName,
                                               SkinShopConfig& out )
{
    out = SkinShopConfig();
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return false;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomShopSupport ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return ResolveSkinShop( levelIndex, locatorName, out );
}

bool CustomShopSupportHack::GetPhoneBoothConfig( int levelIndex,
                                                 const char* locatorName,
                                                 PhoneBoothConfig& out )
{
    out = PhoneBoothConfig();
    if( levelIndex < 0 || levelIndex >= kLevelCount )
    {
        return false;
    }
    if( !MobileModLoader::IsHackRequestedByEnabledMod(
            ModHackIds::CustomShopSupport ) )
    {
        return false;
    }
    std::lock_guard< std::mutex > lock( sMutex );
    ReloadIfNeeded();
    return ResolvePhoneBooth( levelIndex, locatorName, out );
}

std::string CustomShopSupportHack::GetSkinShopItemModelPath(
    const ShopItem& item )
{
    if( item.hasPath && !item.path.empty() )
    {
        return item.path;
    }
    if( item.name.empty() )
    {
        return std::string();
    }
    std::string truncated = item.name.substr( 0, 6 );
    std::string path = "art\\chars\\" + truncated + "_m.p3d";
    if( path.size() > kMaxShopPathLength )
    {
        path.erase( kMaxShopPathLength );
    }
    return path;
}

std::string CustomShopSupportHack::GetPhoneBoothItemModelPath(
    const ShopItem& item )
{
    if( item.hasPath && !item.path.empty() )
    {
        return item.path;
    }
    if( item.name.empty() )
    {
        return std::string();
    }
    std::string path = "art\\cars\\" + item.name + ".p3d";
    if( path.size() > kMaxShopPathLength )
    {
        path.erase( kMaxShopPathLength );
    }
    return path;
}

void CustomShopSupportHack::SetActiveSkinShop( int levelIndex,
                                               const char* locatorName )
{
    SkinShopConfig config;
    const bool found = GetSkinShopConfig( levelIndex, locatorName, config );
    std::lock_guard< std::mutex > lock( sActiveMutex );
    sActiveSkinShop.hasConfig = found;
    sActiveSkinShop.level = found ? levelIndex : -1;
    sActiveSkinShop.config = found ? config : SkinShopConfig();
}

bool CustomShopSupportHack::GetActiveSkinShopConfig( int levelIndex,
                                                     SkinShopConfig& out )
{
    std::lock_guard< std::mutex > lock( sActiveMutex );
    if( !sActiveSkinShop.hasConfig || sActiveSkinShop.level != levelIndex )
    {
        out = SkinShopConfig();
        return false;
    }
    out = sActiveSkinShop.config;
    return true;
}

void CustomShopSupportHack::ClearActiveSkinShop()
{
    std::lock_guard< std::mutex > lock( sActiveMutex );
    sActiveSkinShop = ActiveSkinShop();
}

void CustomShopSupportHack::SetActivePhoneBooth( int levelIndex,
                                                 const char* locatorName )
{
    PhoneBoothConfig config;
    const bool found = GetPhoneBoothConfig( levelIndex, locatorName, config );
    std::lock_guard< std::mutex > lock( sActiveMutex );
    sActivePhoneBooth.hasConfig = found;
    sActivePhoneBooth.level = found ? levelIndex : -1;
    sActivePhoneBooth.config = found ? config : PhoneBoothConfig();
}

bool CustomShopSupportHack::GetActivePhoneBoothConfig(
    int levelIndex, PhoneBoothConfig& out )
{
    std::lock_guard< std::mutex > lock( sActiveMutex );
    if( !sActivePhoneBooth.hasConfig ||
        sActivePhoneBooth.level != levelIndex )
    {
        out = PhoneBoothConfig();
        return false;
    }
    out = sActivePhoneBooth.config;
    return true;
}

void CustomShopSupportHack::ClearActivePhoneBooth()
{
    std::lock_guard< std::mutex > lock( sActiveMutex );
    sActivePhoneBooth = ActivePhoneBooth();
}
