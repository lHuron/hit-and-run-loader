#include "UiModel.h"

#include <algorithm>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            const float kReferenceSize = 720.0f;
            const float kMinScale = 1.0f;
            const float kMaxScale = 2.0f;
            const float kMargin = 16.0f;
            const float kSidebarExpanded = 220.0f;
            const float kSidebarCompact = 72.0f;
            const float kSidebarBrand = 96.0f;
            const float kSectionItemHeight = 56.0f;
            const float kSectionIconSize = 34.0f;
            const float kSectionGap = 8.0f;
            const float kHeaderHeight = 76.0f;
            const float kPlayWidth = 168.0f;
            const float kPlayHeight = 48.0f;
            const float kRefreshWidth = 128.0f;
            const float kRefreshHeight = 38.0f;
            const float kChipHeight = 44.0f;
            const float kChipGap = 6.0f;
            const float kItemHeight = 112.0f;
            const float kItemGap = 10.0f;
            const float kSwitchHitWidth = 88.0f;
            const float kSwitchHitHeight = 52.0f;
            const float kGearHitSize = 48.0f;
            const float kControlGap = 8.0f;
            const float kSidebarTransitionSeconds = 0.18f;
            const int kMaxSettingRows = 12;
            const float kSettingsWidth = 600.0f;
            const float kSettingsRowHeight = 58.0f;
            const float kSettingsHeader = 70.0f;
            const float kSettingsFooter = 66.0f;
            const float kSettingsCloseWidth = 170.0f;
            const float kSettingsCloseHeight = 42.0f;
            const float kSettingsPageSize = 40.0f;
            const float kScreenRowHeight = 72.0f;
            const float kAboutRowHeight = 64.0f;
            const float kAboutLicensesHeight = 150.0f;
            const float kCategoryHeaderHeight = 34.0f;
            const float kCategoryHeaderGap = 6.0f;
            const float kCategoryGroupGap = 18.0f;
            const float kCompatibilityWidth = 680.0f;
            const float kCompatibilityHeader = 68.0f;
            const float kCompatibilityFooter = 64.0f;
            const float kCompatibilityRowHeight = 88.0f;
            const float kCompatibilityRowGap = 6.0f;
            const float kCompatibilityCloseWidth = 170.0f;
            const float kCompatibilityCloseHeight = 42.0f;
            const float kButtonGap = 8.0f;
        }

        Model::Model()
            : m_Section( Section::Mods ),
              m_ItemCount( 0 ),
              m_ScrollOffset( 0.0f ),
              m_ListContentHeight( 0.0f ),
              m_SidebarExpandedWidth( kSidebarExpanded ),
              m_SidebarCompactWidth( kSidebarCompact ),
              m_SidebarTransition( 0.0f ),
              m_SidebarCompact( false ),
              m_ModDependencyButtonVisible( false ),
              m_SettingsOpen( false ),
              m_SettingsModIndex( -1 ),
              m_SettingsCount( 0 ),
              m_SettingsPage( 0 ),
              m_SettingsMaxRows( 1 ),
              m_CompatibilityModal( CompatibilityModalKind::None ),
              m_CompatibilityModIndex( -1 ),
              m_CompatibilityRowCount( 0 ),
              m_CompatibilityReportRevision( 0 ),
              m_CompatibilityScrollOffset( 0.0f ),
              m_CompatibilityContentHeight( 0.0f ),
              m_AboutLicensesExpanded( false )
        {
            m_Layout.width = 1280.0f;
            m_Layout.height = 720.0f;
            m_Layout.settingsRowCount = 0;
            m_Layout.compatibilityRowHeight = 0.0f;
            m_Layout.compatibilityRowGap = 0.0f;
            Recompute();
        }

        void Model::SetViewport( float width, float height )
        {
            const float oldSpan =
                m_SidebarExpandedWidth - m_SidebarCompactWidth;
            const float oldWidth =
                m_SidebarExpandedWidth -
                ( m_SidebarExpandedWidth - m_SidebarCompactWidth ) *
                    m_SidebarTransition;
            const float oldTransition =
                oldSpan > 0.01f
                    ? ( m_SidebarExpandedWidth - oldWidth ) / oldSpan
                    : m_SidebarTransition;
            m_Layout.width = width > 1.0f ? width : 1.0f;
            m_Layout.height = height > 1.0f ? height : 1.0f;
            m_SidebarTransition = oldTransition;
            Recompute();
        }

        float Model::GetWidth() const
        {
            return m_Layout.width;
        }

        float Model::GetHeight() const
        {
            return m_Layout.height;
        }

        float Model::GetScale() const
        {
            return m_Layout.scale;
        }

        const Layout& Model::GetLayout() const
        {
            return m_Layout;
        }

        void Model::SetSection( Section section )
        {
            if( m_Section != section )
            {
                m_Section = section;
                m_ScrollOffset = 0.0f;
                if( section != Section::Hacks )
                {
                    m_GroupStarts.clear();
                }
                Recompute();
            }
        }

        Section Model::GetSection() const
        {
            return m_Section;
        }

        void Model::SetSidebarCompact( bool compact, bool immediate )
        {
            m_SidebarCompact = compact;
            if( immediate )
            {
                m_SidebarTransition = compact ? 1.0f : 0.0f;
            }
            Recompute();
        }

        bool Model::IsSidebarCompact() const
        {
            return m_SidebarCompact;
        }

        void Model::SetModDependencyButtonVisible( bool visible )
        {
            m_ModDependencyButtonVisible = visible;
        }

        bool Model::IsModDependencyButtonVisible() const
        {
            return m_ModDependencyButtonVisible;
        }

        float Model::GetSidebarWidth() const
        {
            return m_SidebarExpandedWidth +
                   ( m_SidebarCompactWidth - m_SidebarExpandedWidth ) *
                       m_SidebarTransition;
        }

        float Model::GetSidebarTransition() const
        {
            return m_SidebarTransition;
        }

        bool Model::IsSidebarAnimating() const
        {
            const float target = m_SidebarCompact ? 1.0f : 0.0f;
            return m_SidebarTransition != target;
        }

        void Model::Update( float deltaSeconds )
        {
            if( deltaSeconds <= 0.0f )
            {
                return;
            }
            const float target = m_SidebarCompact ? 1.0f : 0.0f;
            if( m_SidebarTransition == target )
            {
                return;
            }
            const float step = deltaSeconds / kSidebarTransitionSeconds;
            if( m_SidebarTransition < target - step )
            {
                m_SidebarTransition += step;
            }
            else if( m_SidebarTransition > target + step )
            {
                m_SidebarTransition -= step;
            }
            else
            {
                m_SidebarTransition = target;
            }
            Recompute();
        }

        void Model::SetItemCount( unsigned int count )
        {
            m_ItemCount = count;
            RecomputeListMetrics();
            m_ScrollOffset = std::min( m_ScrollOffset, GetMaxScroll() );
        }

        unsigned int Model::GetItemCount() const
        {
            return m_ItemCount;
        }

        void Model::SetListGroups( const std::vector< unsigned int >& groupStarts )
        {
            m_GroupStarts = groupStarts;
            std::sort( m_GroupStarts.begin(), m_GroupStarts.end() );
            m_GroupStarts.erase(
                std::unique( m_GroupStarts.begin(), m_GroupStarts.end() ),
                m_GroupStarts.end() );
            RecomputeListMetrics();
            m_ScrollOffset = std::min( m_ScrollOffset, GetMaxScroll() );
        }

        unsigned int Model::GetListGroupCount() const
        {
            return static_cast< unsigned int >( m_GroupHeaderOffsets.size() );
        }

        Rect Model::GetGroupHeaderRect( unsigned int groupIndex ) const
        {
            Rect rect;
            rect.x = m_Layout.listArea.x;
            rect.width = m_Layout.listArea.width;
            rect.height = kCategoryHeaderHeight * m_Layout.scale;
            rect.y = m_Layout.listArea.y - m_ScrollOffset;
            if( groupIndex < m_GroupHeaderOffsets.size() )
            {
                rect.y += m_GroupHeaderOffsets[ groupIndex ];
            }
            return rect;
        }

        float Model::GetListContentHeight() const
        {
            return m_ListContentHeight;
        }

        void Model::SetScrollOffset( float offset )
        {
            m_ScrollOffset = std::max( 0.0f, std::min( offset, GetMaxScroll() ) );
        }

        void Model::ScrollBy( float delta )
        {
            if( m_CompatibilityModal != CompatibilityModalKind::None )
            {
                SetCompatibilityScrollOffset( m_CompatibilityScrollOffset + delta );
                return;
            }
            SetScrollOffset( m_ScrollOffset + delta );
        }

        float Model::GetScrollOffset() const
        {
            return m_ScrollOffset;
        }

        float Model::GetMaxScroll() const
        {
            if( m_ItemCount == 0 )
            {
                return 0.0f;
            }
            return std::max( 0.0f, m_ListContentHeight - m_Layout.listArea.height );
        }

        void Model::OpenSettings( int modIndex, unsigned int settingCount )
        {
            m_CompatibilityModal = CompatibilityModalKind::None;
            m_CompatibilityModIndex = -1;
            m_CompatibilityRowCount = 0;
            m_CompatibilityReportRevision = 0;
            m_CompatibilityScrollOffset = 0.0f;
            m_CompatibilityContentHeight = 0.0f;

            m_SettingsOpen = true;
            m_SettingsModIndex = modIndex;
            m_SettingsCount = settingCount;
            m_SettingsPage = 0;
            RecomputeSettings();
        }

        void Model::CloseSettings()
        {
            m_SettingsOpen = false;
            m_SettingsModIndex = -1;
            m_SettingsCount = 0;
            m_SettingsPage = 0;
            m_Layout.settingsRowCount = 0;
        }

        bool Model::IsSettingsOpen() const
        {
            return m_SettingsOpen;
        }

        int Model::GetSettingsModIndex() const
        {
            return m_SettingsModIndex;
        }

        unsigned int Model::GetSettingsCount() const
        {
            return m_SettingsCount;
        }

        unsigned int Model::GetSettingsPage() const
        {
            return m_SettingsPage;
        }

        void Model::SetSettingsPage( unsigned int page )
        {
            if( !m_SettingsOpen )
            {
                return;
            }
            const unsigned int pages = GetSettingsPageCount();
            m_SettingsPage = pages == 0 ? 0 : std::min( page, pages - 1 );
            RecomputeSettings();
        }

        void Model::OpenCompatibilityReport( unsigned int rowCount,
                                             unsigned long long reportRevision )
        {
            m_SettingsOpen = false;
            m_SettingsModIndex = -1;
            m_SettingsCount = 0;
            m_SettingsPage = 0;
            m_Layout.settingsRowCount = 0;

            m_CompatibilityModal = CompatibilityModalKind::Report;
            m_CompatibilityModIndex = -1;
            m_CompatibilityRowCount = rowCount;
            m_CompatibilityReportRevision = reportRevision;
            m_CompatibilityScrollOffset = 0.0f;
            RecomputeCompatibilityModal();
        }

        void Model::OpenModDetail( int modIndex, unsigned int rowCount,
                                   unsigned long long reportRevision )
        {
            m_SettingsOpen = false;
            m_SettingsModIndex = -1;
            m_SettingsCount = 0;
            m_SettingsPage = 0;
            m_Layout.settingsRowCount = 0;

            m_CompatibilityModal = CompatibilityModalKind::ModDetail;
            m_CompatibilityModIndex = modIndex;
            m_CompatibilityRowCount = rowCount;
            m_CompatibilityReportRevision = reportRevision;
            m_CompatibilityScrollOffset = 0.0f;
            RecomputeCompatibilityModal();
        }

        void Model::CloseCompatibilityModal()
        {
            m_CompatibilityModal = CompatibilityModalKind::None;
            m_CompatibilityModIndex = -1;
            m_CompatibilityRowCount = 0;
            m_CompatibilityReportRevision = 0;
            m_CompatibilityScrollOffset = 0.0f;
            m_CompatibilityContentHeight = 0.0f;
        }

        bool Model::IsCompatibilityModalOpen() const
        {
            return m_CompatibilityModal != CompatibilityModalKind::None;
        }

        CompatibilityModalKind Model::GetCompatibilityModalKind() const
        {
            return m_CompatibilityModal;
        }

        int Model::GetCompatibilityModalModIndex() const
        {
            return m_CompatibilityModIndex;
        }

        unsigned long long
        Model::GetCompatibilityModalReportRevision() const
        {
            return m_CompatibilityReportRevision;
        }

        void Model::SetCompatibilityModalReportRevision(
            unsigned long long reportRevision )
        {
            if( m_CompatibilityModal != CompatibilityModalKind::None )
            {
                m_CompatibilityReportRevision = reportRevision;
            }
        }

        unsigned int Model::GetCompatibilityModalRowCount() const
        {
            return m_CompatibilityRowCount;
        }

        float Model::GetCompatibilityScrollOffset() const
        {
            return m_CompatibilityScrollOffset;
        }

        void Model::SetCompatibilityScrollOffset( float offset )
        {
            const float maxScroll = GetCompatibilityMaxScroll();
            m_CompatibilityScrollOffset =
                std::max( 0.0f, std::min( offset, maxScroll ) );
        }

        float Model::GetCompatibilityContentHeight() const
        {
            return m_CompatibilityContentHeight;
        }

        float Model::GetCompatibilityMaxScroll() const
        {
            if( m_CompatibilityModal == CompatibilityModalKind::None )
            {
                return 0.0f;
            }
            return std::max( 0.0f, m_CompatibilityContentHeight -
                                      m_Layout.compatibilityList.height );
        }

        Rect Model::GetCompatibilityRowRect( unsigned int index ) const
        {
            Rect rect = m_Layout.compatibilityList;
            rect.height = m_Layout.compatibilityRowHeight;
            rect.y = m_Layout.compatibilityList.y - m_CompatibilityScrollOffset +
                     static_cast< float >( index ) *
                         ( m_Layout.compatibilityRowHeight +
                           m_Layout.compatibilityRowGap );
            return rect;
        }

        unsigned int Model::GetSettingsPageCount() const
        {
            if( m_SettingsMaxRows == 0 )
            {
                return 0;
            }
            return ( m_SettingsCount + m_SettingsMaxRows - 1 ) / m_SettingsMaxRows;
        }

        int Model::GetSettingsRowAt( unsigned int row ) const
        {
            const int index = static_cast< int >(
                m_SettingsPage * m_SettingsMaxRows + row );
            return index < static_cast< int >( m_SettingsCount ) ? index : -1;
        }

        void Model::SetAboutLicensesExpanded( bool expanded )
        {
            m_AboutLicensesExpanded = expanded;
            if( m_Section == Section::About )
            {
                Recompute();
            }
        }

        bool Model::IsAboutLicensesExpanded() const
        {
            return m_AboutLicensesExpanded;
        }

        Hit Model::HitTest( float x, float y ) const
        {
            if( m_CompatibilityModal != CompatibilityModalKind::None )
            {
                if( m_Layout.compatibilityClose.Contains( x, y ) )
                {
                    return Hit( Action::CloseCompatibilityModal );
                }
                if( m_Layout.compatibilityList.Contains( x, y ) )
                {
                    // Drag-scrollable modal contents. PointerController only
                    // scrolls Action::List drags and Model::ScrollBy routes
                    // them into the modal while it is open.
                    return Hit( Action::List );
                }
                return Hit(); // modal: nothing behind reacts
            }
            if( m_SettingsOpen )
            {
                if( m_Layout.settingsClose.Contains( x, y ) )
                {
                    return Hit( Action::CloseSettings );
                }
                if( GetSettingsPageCount() > 1 )
                {
                    if( m_Layout.settingsPageUp.Contains( x, y ) )
                    {
                        return Hit( Action::SettingsPageUp );
                    }
                    if( m_Layout.settingsPageDown.Contains( x, y ) )
                    {
                        return Hit( Action::SettingsPageDown );
                    }
                }
                for( unsigned int i = 0; i < m_Layout.settingsRowCount; ++i )
                {
                    if( m_Layout.settingsRows[ i ].Contains( x, y ) )
                    {
                        const int row = GetSettingsRowAt( i );
                        if( row >= 0 )
                        {
                            return Hit( Action::SettingRow, row );
                        }
                    }
                }
                return Hit(); // modal: nothing behind reacts
            }

            // Left navigation sidebar.
            for( int i = 0; i < 4; ++i )
            {
                if( m_Layout.sectionItems[ i ].Contains( x, y ) )
                {
                    return Hit( Action::OpenSection, i );
                }
            }
            // Nothing else lives inside the sidebar area.
            if( m_Layout.sidebar.Contains( x, y ) )
            {
                return Hit();
            }

            if( m_Layout.playButton.Contains( x, y ) )
            {
                return Hit( Action::Play );
            }

            if( m_Section == Section::Mods )
            {
                if( m_Layout.refreshButton.Contains( x, y ) )
                {
                    return Hit( Action::Refresh );
                }
                for( int i = 0; i < 2; ++i )
                {
                    if( m_Layout.filterChips[ i ].Contains( x, y ) )
                    {
                        return Hit( Action::Filter, i );
                    }
                }
                if( m_Layout.sortButton.Contains( x, y ) )
                {
                    return Hit( Action::Sort );
                }
                if( m_Layout.listArea.Contains( x, y ) )
                {
                    for( unsigned int i = 0; i < m_ItemCount; ++i )
                    {
                        if( m_ModDependencyButtonVisible &&
                            GetItemDiagnosticRect( i ).Contains( x, y ) )
                        {
                            return Hit( Action::OpenModDiagnostic,
                                        static_cast< int >( i ) );
                        }
                        if( GetItemGearRect( i ).Contains( x, y ) )
                        {
                            return Hit( Action::OpenSettings, static_cast< int >( i ) );
                        }
                        if( GetItemSwitchRect( i ).Contains( x, y ) )
                        {
                            return Hit( Action::ToggleMod, static_cast< int >( i ) );
                        }
                    }
                    return Hit( Action::List );
                }
            }
            else if( m_Section == Section::Hacks )
            {
                if( m_Layout.listArea.Contains( x, y ) )
                {
                    for( unsigned int i = 0; i < m_ItemCount; ++i )
                    {
                        if( GetItemGearRect( i ).Contains( x, y ) )
                        {
                            return Hit( Action::OpenHackSettings,
                                        static_cast< int >( i ) );
                        }
                        if( GetItemSwitchRect( i ).Contains( x, y ) )
                        {
                            return Hit( Action::ToggleHack,
                                        static_cast< int >( i ) );
                        }
                    }
                    return Hit( Action::List );
                }
            }
            else if( m_Section == Section::Settings )
            {
                if( m_Layout.compactToggle.Contains( x, y ) )
                {
                    return Hit( Action::ToggleCompactSidebar );
                }
                if( m_Layout.modDependencyToggle.Contains( x, y ) )
                {
                    return Hit( Action::ToggleModDependencyButton );
                }
                if( m_Layout.languageChoice.Contains( x, y ) )
                {
                    return Hit( Action::CycleLanguage );
                }
            }
            else if( m_Section == Section::About )
            {
                if( m_Layout.aboutLicensesButton.Contains( x, y ) )
                {
                    return Hit( Action::AboutLicenses );
                }
            }
            return Hit();
        }

        bool Model::IsInList( float x, float y ) const
        {
            return ( m_Section == Section::Mods || m_Section == Section::Hacks ) &&
                   m_Layout.listArea.Contains( x, y );
        }

        Rect Model::GetItemRect( unsigned int index ) const
        {
            Rect rect;
            rect.x = m_Layout.listArea.x;
            float offset =
                static_cast< float >( index ) *
                ( m_Layout.itemHeight + m_Layout.itemGap );
            if( index < m_ItemOffsets.size() )
            {
                offset = m_ItemOffsets[ index ];
            }
            rect.y = m_Layout.listArea.y - m_ScrollOffset + offset;
            rect.width = m_Layout.listArea.width;
            rect.height = m_Layout.itemHeight;
            return rect;
        }

        Rect Model::GetItemSwitchRect( unsigned int index ) const
        {
            const Rect card = GetItemRect( index );
            Rect rect;
            rect.width = m_Layout.switchHitWidth;
            rect.height = m_Layout.switchHitHeight;
            rect.x = card.Right() - 12.0f * m_Layout.scale - rect.width;
            rect.y = card.y + ( card.height - rect.height ) * 0.5f;
            return rect;
        }

        Rect Model::GetItemGearRect( unsigned int index ) const
        {
            const Rect toggle = GetItemSwitchRect( index );
            Rect rect;
            rect.width = m_Layout.gearHitSize;
            rect.height = m_Layout.gearHitSize;
            rect.x = toggle.x - kControlGap * m_Layout.scale - rect.width;
            rect.y = toggle.y + ( toggle.height - rect.height ) * 0.5f;
            return rect;
        }

        Rect Model::GetItemDiagnosticRect( unsigned int index ) const
        {
            const Rect gear = GetItemGearRect( index );
            Rect rect;
            rect.width = gear.width;
            rect.height = gear.height;
            rect.x = gear.x - kButtonGap * m_Layout.scale - rect.width;
            rect.y = gear.y;
            return rect;
        }

        void Model::Recompute()
        {
            const float shortest = std::min( m_Layout.width, m_Layout.height );
            m_Layout.scale = std::max( kMinScale, std::min( kMaxScale, shortest / kReferenceSize ) );
            const float s = m_Layout.scale;
            const float margin = kMargin * s;

            m_SidebarExpandedWidth = kSidebarExpanded * s;
            m_SidebarCompactWidth = kSidebarCompact * s;
            RecomputeSidebar();

            // Header + content on the right of the sidebar.
            float sidebarRight = GetSidebarWidth();
            const float mainX = sidebarRight;
            const float mainWidth = std::max( 0.0f, m_Layout.width - sidebarRight );

            m_Layout.header.x = mainX;
            m_Layout.header.y = 0.0f;
            m_Layout.header.width = mainWidth;
            m_Layout.header.height = kHeaderHeight * s;

            m_Layout.playButton.width = kPlayWidth * s;
            m_Layout.playButton.height = kPlayHeight * s;
            m_Layout.playButton.x =
                std::max( mainX + margin, m_Layout.width - margin - m_Layout.playButton.width );
            m_Layout.playButton.y = ( m_Layout.header.height - m_Layout.playButton.height ) * 0.5f;

            m_Layout.title.x = mainX + margin;
            m_Layout.title.y = 8.0f * s;
            m_Layout.title.width =
                std::max( 0.0f, m_Layout.playButton.x - m_Layout.title.x - margin );
            m_Layout.title.height = m_Layout.header.height * 0.55f;
            m_Layout.subtitle = m_Layout.title;
            m_Layout.subtitle.y = m_Layout.title.y + m_Layout.title.height;
            m_Layout.subtitle.height = m_Layout.header.height * 0.35f;

            const float contentTop = m_Layout.header.Bottom() + 8.0f * s;
            m_Layout.content.x = mainX + margin;
            m_Layout.content.y = contentTop;
            m_Layout.content.width = std::max( 0.0f, mainWidth - margin * 2.0f );
            m_Layout.content.height =
                std::max( 0.0f, m_Layout.height - contentTop - margin );

            // Mods controls.
            m_Layout.refreshButton.width = kRefreshWidth * s;
            m_Layout.refreshButton.height = kRefreshHeight * s;
            m_Layout.refreshButton.x =
                m_Layout.content.Right() - m_Layout.refreshButton.width - 12.0f * s;
            m_Layout.refreshButton.y = m_Layout.content.y + 12.0f * s;

            const float available = m_Layout.content.width - 16.0f * s;
            const int columns = available >= 420.0f * s ? 3 : 2;
            const float chipWidth =
                ( available - kChipGap * s * static_cast< float >( columns - 1 ) ) /
                static_cast< float >( columns );
            const float chipHeight = kChipHeight * s;
            const float chipStartX = m_Layout.content.x + 8.0f * s;
            const float chipStartY = m_Layout.refreshButton.Bottom() + 10.0f * s;

            for( int i = 0; i < 2; ++i )
            {
                const int row = i / columns;
                const int column = i % columns;
                m_Layout.filterChips[ i ].x =
                    chipStartX + static_cast< float >( column ) * ( chipWidth + kChipGap * s );
                m_Layout.filterChips[ i ].y =
                    chipStartY + static_cast< float >( row ) * ( chipHeight + kChipGap * s );
                m_Layout.filterChips[ i ].width = chipWidth;
                m_Layout.filterChips[ i ].height = chipHeight;
            }

            const int sortIndex = 2;
            const int sortRow = sortIndex / columns;
            const int sortColumn = sortIndex % columns;
            m_Layout.sortButton.x =
                chipStartX + static_cast< float >( sortColumn ) * ( chipWidth + kChipGap * s );
            m_Layout.sortButton.y =
                chipStartY + static_cast< float >( sortRow ) * ( chipHeight + kChipGap * s );
            m_Layout.sortButton.width = chipWidth;
            m_Layout.sortButton.height = chipHeight;

            const int controls = 3; // 2 filters + sort
            const int rows = ( controls + columns - 1 ) / columns;
            const float modsListY = chipStartY +
                static_cast< float >( rows ) * ( chipHeight + kChipGap * s ) -
                kChipGap * s + 8.0f * s;
            if( m_Section == Section::Hacks )
            {
                m_Layout.listArea.x = m_Layout.content.x + 8.0f * s;
                m_Layout.listArea.y = m_Layout.content.y + 8.0f * s;
                m_Layout.listArea.width = m_Layout.content.width - 16.0f * s;
                m_Layout.listArea.height = std::max(
                    0.0f, m_Layout.content.height - 16.0f * s );
            }
            else
            {
                m_Layout.listArea.x = m_Layout.content.x + 8.0f * s;
                m_Layout.listArea.y = modsListY;
                m_Layout.listArea.width = m_Layout.content.width - 16.0f * s;
                m_Layout.listArea.height = std::max(
                    0.0f, m_Layout.content.Bottom() - m_Layout.listArea.y - 8.0f * s );
            }

            // Hacks reuses the list area directly under a small heading strip.
            // (When the section is Hacks, the list fills the content card.)

            m_Layout.itemHeight = kItemHeight * s;
            m_Layout.itemGap = kItemGap * s;
            m_Layout.switchHitWidth = kSwitchHitWidth * s;
            m_Layout.switchHitHeight = kSwitchHitHeight * s;
            m_Layout.gearHitSize = kGearHitSize * s;
            m_Layout.compatibilityRowHeight = kCompatibilityRowHeight * s;
            m_Layout.compatibilityRowGap = kCompatibilityRowGap * s;

            // Settings screen card.
            const float cardPad = 10.0f * s;
            m_Layout.settingsCard.x = m_Layout.content.x + cardPad;
            m_Layout.settingsCard.y = m_Layout.content.y + cardPad;
            m_Layout.settingsCard.width =
                std::max( 0.0f, m_Layout.content.width - cardPad * 2.0f );
            m_Layout.settingsCard.height = kScreenRowHeight * 6.0f * s;
            m_Layout.compactRow.x = m_Layout.settingsCard.x;
            m_Layout.compactRow.y = m_Layout.settingsCard.y;
            m_Layout.compactRow.width = m_Layout.settingsCard.width;
            m_Layout.compactRow.height = kScreenRowHeight * s;
            m_Layout.compactToggle.width = m_Layout.switchHitWidth;
            m_Layout.compactToggle.height = m_Layout.switchHitHeight;
            m_Layout.compactToggle.x =
                m_Layout.compactRow.Right() - 12.0f * s - m_Layout.compactToggle.width;
            m_Layout.compactToggle.y =
                m_Layout.compactRow.y +
                ( m_Layout.compactRow.height - m_Layout.compactToggle.height ) * 0.5f;

            m_Layout.modDependencyRow.x = m_Layout.settingsCard.x;
            m_Layout.modDependencyRow.y =
                m_Layout.settingsCard.y + kScreenRowHeight * s;
            m_Layout.modDependencyRow.width = m_Layout.settingsCard.width;
            m_Layout.modDependencyRow.height = kScreenRowHeight * s;
            m_Layout.modDependencyToggle.width = m_Layout.switchHitWidth;
            m_Layout.modDependencyToggle.height = m_Layout.switchHitHeight;
            m_Layout.modDependencyToggle.x =
                m_Layout.modDependencyRow.Right() - 12.0f * s -
                m_Layout.modDependencyToggle.width;
            m_Layout.modDependencyToggle.y =
                m_Layout.modDependencyRow.y +
                ( m_Layout.modDependencyRow.height -
                  m_Layout.modDependencyToggle.height ) * 0.5f;

            m_Layout.languageRow.x = m_Layout.settingsCard.x;
            m_Layout.languageRow.y =
                m_Layout.settingsCard.y + kScreenRowHeight * 5.0f * s;
            m_Layout.languageRow.width = m_Layout.settingsCard.width;
            m_Layout.languageRow.height = kScreenRowHeight * s;
            m_Layout.languageChoice.width = 190.0f * s;
            m_Layout.languageChoice.height = m_Layout.switchHitHeight;
            m_Layout.languageChoice.x =
                m_Layout.languageRow.Right() - 12.0f * s -
                m_Layout.languageChoice.width;
            m_Layout.languageChoice.y =
                m_Layout.languageRow.y +
                ( m_Layout.languageRow.height -
                  m_Layout.languageChoice.height ) * 0.5f;

            // About card.
            m_Layout.aboutCard.x = m_Layout.content.x + cardPad;
            m_Layout.aboutCard.y = m_Layout.content.y + cardPad;
            m_Layout.aboutCard.width =
                std::max( 0.0f, m_Layout.content.width - cardPad * 2.0f );
            const float aboutHeight =
                kAboutRowHeight * 4.0f * s +
                ( m_AboutLicensesExpanded ? kAboutLicensesHeight * s : 0.0f );
            m_Layout.aboutCard.height = aboutHeight;
            for( int i = 0; i < 3; ++i )
            {
                m_Layout.aboutRows[ i ].x = m_Layout.aboutCard.x;
                m_Layout.aboutRows[ i ].width = m_Layout.aboutCard.width;
                m_Layout.aboutRows[ i ].y =
                    m_Layout.aboutCard.y + static_cast< float >( i ) * kAboutRowHeight * s;
                m_Layout.aboutRows[ i ].height = kAboutRowHeight * s;
            }
            m_Layout.aboutLicensesButton.x = m_Layout.aboutCard.x;
            m_Layout.aboutLicensesButton.width = m_Layout.aboutCard.width;
            m_Layout.aboutLicensesButton.y =
                m_Layout.aboutCard.y + 3.0f * kAboutRowHeight * s;
            m_Layout.aboutLicensesButton.height = kAboutRowHeight * s;
            m_Layout.aboutLicensesArea = m_Layout.aboutLicensesButton;
            m_Layout.aboutLicensesArea.y = m_Layout.aboutLicensesButton.Bottom();
            m_Layout.aboutLicensesArea.height = m_AboutLicensesExpanded
                ? kAboutLicensesHeight * s
                : 0.0f;

            if( m_SettingsOpen )
            {
                RecomputeSettings();
            }
            if( m_CompatibilityModal != CompatibilityModalKind::None )
            {
                RecomputeCompatibilityModal();
            }

            RecomputeListMetrics();
            m_ScrollOffset = std::min( m_ScrollOffset, GetMaxScroll() );
        }

        void Model::RecomputeListMetrics()
        {
            const float s = m_Layout.scale;
            m_ItemOffsets.assign( m_ItemCount, 0.0f );
            m_GroupHeaderOffsets.clear();
            m_ListContentHeight = 0.0f;
            if( m_ItemCount == 0 )
            {
                return;
            }

            if( m_GroupStarts.empty() )
            {
                float y = 0.0f;
                for( unsigned int i = 0; i < m_ItemCount; ++i )
                {
                    m_ItemOffsets[ i ] = y;
                    y += m_Layout.itemHeight + m_Layout.itemGap;
                }
                m_ListContentHeight =
                    y - m_Layout.itemGap;
                return;
            }

            std::vector< unsigned int > starts;
            for( std::size_t i = 0; i < m_GroupStarts.size(); ++i )
            {
                if( m_GroupStarts[ i ] < m_ItemCount )
                {
                    starts.push_back( m_GroupStarts[ i ] );
                }
            }
            if( starts.empty() )
            {
                float y = 0.0f;
                for( unsigned int i = 0; i < m_ItemCount; ++i )
                {
                    m_ItemOffsets[ i ] = y;
                    y += m_Layout.itemHeight + m_Layout.itemGap;
                }
                m_ListContentHeight = y - m_Layout.itemGap;
                return;
            }

            float y = 0.0f;
            std::size_t nextGroup = 0;
            for( unsigned int i = 0; i < m_ItemCount; ++i )
            {
                if( nextGroup < starts.size() && starts[ nextGroup ] == i )
                {
                    if( nextGroup > 0 )
                    {
                        y += kCategoryGroupGap * s;
                    }
                    m_GroupHeaderOffsets.push_back( y );
                    y += ( kCategoryHeaderHeight + kCategoryHeaderGap ) * s;
                    ++nextGroup;
                }
                else if( i > 0 )
                {
                    y += m_Layout.itemGap;
                }
                m_ItemOffsets[ i ] = y;
                y += m_Layout.itemHeight;
            }
            m_ListContentHeight = y;
        }

        void Model::RecomputeSidebar()
        {
            const float s = m_Layout.scale;
            const float width = GetSidebarWidth();

            m_Layout.sidebar.x = 0.0f;
            m_Layout.sidebar.y = 0.0f;
            m_Layout.sidebar.width = width;
            m_Layout.sidebar.height = m_Layout.height;

            m_Layout.sidebarBrand.x = 0.0f;
            m_Layout.sidebarBrand.y = 0.0f;
            m_Layout.sidebarBrand.width = width;
            m_Layout.sidebarBrand.height = kSidebarBrand * s;

            const float itemX = 12.0f * s;
            const float itemWidth = std::max( 0.0f, width - itemX * 2.0f );
            const float iconSize = kSectionIconSize * s;
            const float iconX = 36.0f * s - iconSize * 0.5f;
            float y = kSidebarBrand * s;

            for( int i = 0; i < 4; ++i )
            {
                Rect item;
                item.x = itemX;
                item.y = y;
                item.width = itemWidth;
                item.height = kSectionItemHeight * s;
                m_Layout.sectionItems[ i ] = item;

                Rect icon;
                icon.width = iconSize;
                icon.height = iconSize;
                icon.x = iconX;
                icon.y = item.y + ( item.height - icon.height ) * 0.5f;
                m_Layout.sectionIcons[ i ] = icon;

                Rect label;
                label.x = 60.0f * s;
                label.y = item.y;
                label.width = std::max( 0.0f, width - label.x - 8.0f * s );
                label.height = item.height;
                m_Layout.sectionLabels[ i ] = label;

                y += ( kSectionItemHeight + kSectionGap ) * s;
            }
        }

        void Model::RecomputeSettings()
        {
            const float s = m_Layout.scale;
            const float rowHeight = kSettingsRowHeight * s;
            const float header = kSettingsHeader * s;
            const float footer = kSettingsFooter * s;

            const float available = m_Layout.height - kMargin * 2.0f * s - header - footer;
            unsigned int maxRows = static_cast< unsigned int >(
                std::max( 1.0f, available / rowHeight ) );
            maxRows = std::min< unsigned int >( maxRows, kMaxSettingRows );
            m_SettingsMaxRows = maxRows;

            const unsigned int pages = GetSettingsPageCount();
            if( pages > 0 && m_SettingsPage >= pages )
            {
                m_SettingsPage = pages - 1;
            }

            const unsigned int remaining =
                m_SettingsCount > m_SettingsPage * m_SettingsMaxRows
                    ? m_SettingsCount - m_SettingsPage * m_SettingsMaxRows
                    : 0;
            const unsigned int rows = std::min( remaining, m_SettingsMaxRows );
            m_Layout.settingsRowCount = rows;

            const float panelWidth = std::min( m_Layout.width - kMargin * 2.0f * s,
                                               kSettingsWidth * s );
            const float panelHeight = header + static_cast< float >( rows ) * rowHeight + footer;
            m_Layout.settingsPanel.x = ( m_Layout.width - panelWidth ) * 0.5f;
            m_Layout.settingsPanel.y = ( m_Layout.height - panelHeight ) * 0.5f;
            m_Layout.settingsPanel.width = panelWidth;
            m_Layout.settingsPanel.height = panelHeight;

            m_Layout.settingsTitle.x = m_Layout.settingsPanel.x + 20.0f * s;
            m_Layout.settingsTitle.y = m_Layout.settingsPanel.y;
            m_Layout.settingsTitle.width = panelWidth - 40.0f * s;
            m_Layout.settingsTitle.height = header;

            for( unsigned int i = 0; i < rows; ++i )
            {
                m_Layout.settingsRows[ i ].x = m_Layout.settingsPanel.x + 10.0f * s;
                m_Layout.settingsRows[ i ].y =
                    m_Layout.settingsPanel.y + header + static_cast< float >( i ) * rowHeight;
                m_Layout.settingsRows[ i ].width = panelWidth - 20.0f * s;
                m_Layout.settingsRows[ i ].height = rowHeight;
            }

            m_Layout.settingsClose.width = kSettingsCloseWidth * s;
            m_Layout.settingsClose.height = kSettingsCloseHeight * s;
            m_Layout.settingsClose.x =
                m_Layout.settingsPanel.x + ( panelWidth - m_Layout.settingsClose.width ) * 0.5f;
            m_Layout.settingsClose.y =
                m_Layout.settingsPanel.Bottom() - footer +
                ( footer - m_Layout.settingsClose.height ) * 0.5f;

            const float pageSize = kSettingsPageSize * s;
            m_Layout.settingsPageUp.width = pageSize;
            m_Layout.settingsPageUp.height = pageSize;
            m_Layout.settingsPageUp.x = m_Layout.settingsPanel.x + 16.0f * s;
            m_Layout.settingsPageUp.y =
                m_Layout.settingsPanel.Bottom() - footer + ( footer - pageSize ) * 0.5f;
            m_Layout.settingsPageDown = m_Layout.settingsPageUp;
            m_Layout.settingsPageDown.x =
                m_Layout.settingsPanel.Right() - 16.0f * s - pageSize;
        }

        void Model::RecomputeCompatibilityModal()
        {
            if( m_CompatibilityModal == CompatibilityModalKind::None )
            {
                return;
            }
            const float s = m_Layout.scale;
            const float margin = kMargin * s;
            const float panelWidth = std::max(
                0.0f, std::min( m_Layout.width - margin * 2.0f,
                                kCompatibilityWidth * s ) );
            const float panelHeight =
                std::max( 0.0f, m_Layout.height - margin * 2.0f );
            const float header = kCompatibilityHeader * s;
            const float footer = kCompatibilityFooter * s;

            m_Layout.compatibilityPanel.x =
                ( m_Layout.width - panelWidth ) * 0.5f;
            m_Layout.compatibilityPanel.y =
                ( m_Layout.height - panelHeight ) * 0.5f;
            m_Layout.compatibilityPanel.width = panelWidth;
            m_Layout.compatibilityPanel.height = panelHeight;

            m_Layout.compatibilityTitle.x =
                m_Layout.compatibilityPanel.x + 20.0f * s;
            m_Layout.compatibilityTitle.y = m_Layout.compatibilityPanel.y;
            m_Layout.compatibilityTitle.width =
                std::max( 0.0f, panelWidth - 40.0f * s );
            m_Layout.compatibilityTitle.height = header;

            const float footerTop = m_Layout.compatibilityPanel.Bottom() - footer;
            m_Layout.compatibilityList.x =
                m_Layout.compatibilityPanel.x + 14.0f * s;
            m_Layout.compatibilityList.y =
                m_Layout.compatibilityPanel.y + header;
            m_Layout.compatibilityList.width =
                std::max( 0.0f, panelWidth - 28.0f * s );
            m_Layout.compatibilityList.height = std::max(
                0.0f, footerTop - m_Layout.compatibilityList.y );

            m_Layout.compatibilityRowHeight = kCompatibilityRowHeight * s;
            m_Layout.compatibilityRowGap = kCompatibilityRowGap * s;
            const float rowStep =
                m_Layout.compatibilityRowHeight +
                m_Layout.compatibilityRowGap;
            m_CompatibilityContentHeight = m_CompatibilityRowCount == 0
                ? 0.0f
                : static_cast< float >( m_CompatibilityRowCount ) * rowStep -
                      m_Layout.compatibilityRowGap;
            m_CompatibilityScrollOffset = std::max(
                0.0f, std::min( m_CompatibilityScrollOffset,
                                GetCompatibilityMaxScroll() ) );

            m_Layout.compatibilityClose.width = kCompatibilityCloseWidth * s;
            m_Layout.compatibilityClose.height = kCompatibilityCloseHeight * s;
            m_Layout.compatibilityClose.x =
                m_Layout.compatibilityPanel.x +
                ( panelWidth - m_Layout.compatibilityClose.width ) * 0.5f;
            m_Layout.compatibilityClose.y =
                footerTop +
                ( footer - m_Layout.compatibilityClose.height ) * 0.5f;
        }
    }
}
