#ifndef MOBILE_MOD_LOADER_UI_MODEL_H
#define MOBILE_MOD_LOADER_UI_MODEL_H

#include "UiTypes.h"

#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        enum class Section
        {
            Mods,
            Hacks,
            Settings,
            About
        };

        enum class Action
        {
            None,
            Play,
            OpenSection,
            Refresh,
            List,
            Filter,
            Sort,
            ToggleMod,
            ToggleHack,
            OpenHackSettings,
            OpenSettings,
            CloseSettings,
            SettingRow,
            SettingsPageUp,
            SettingsPageDown,
            ToggleCompactSidebar,
            ToggleModDependencyButton,
            CycleLanguage,
            AboutLicenses,
            OpenCompatibilityReport,
            OpenModDiagnostic,
            CloseCompatibilityModal
        };

        enum class CompatibilityModalKind
        {
            None,
            Report,
            ModDetail
        };

        struct Hit
        {
            Hit()
                : action( Action::None ),
                  index( -1 )
            {
            }

            Hit( Action actionValue, int indexValue = -1 )
                : action( actionValue ),
                  index( indexValue )
            {
            }

            bool operator==( const Hit& other ) const
            {
                return action == other.action && index == other.index;
            }

            Action action;
            int index;
        };

        struct Layout
        {
            float width;
            float height;
            float scale;

            Rect sidebar;
            Rect sidebarBrand;
            Rect sectionItems[ 4 ];
            Rect sectionIcons[ 4 ];
            Rect sectionLabels[ 4 ];

            Rect header;
            Rect title;
            Rect subtitle;
            Rect playButton;

            Rect content;
            Rect refreshButton;
            Rect filterChips[ 2 ];
            Rect sortButton;
            Rect listArea;

            // Settings screen.
            Rect settingsCard;
            Rect compactRow;
            Rect compactToggle;
            Rect modDependencyRow;
            Rect modDependencyToggle;
            Rect languageRow;
            Rect languageChoice;

            // About screen.
            Rect aboutCard;
            Rect aboutRows[ 3 ];
            Rect aboutLicensesButton;
            Rect aboutLicensesArea;

            // Per-mod settings modal (valid while open).
            Rect settingsPanel;
            Rect settingsTitle;
            Rect settingsClose;
            Rect settingsRows[ 12 ];
            Rect settingsPageUp;
            Rect settingsPageDown;
            unsigned int settingsRowCount;

            // Compatibility report / per-mod diagnostics modal (valid while
            // open). Rows are scrolled inside compatibilityList.
            Rect compatibilityPanel;
            Rect compatibilityTitle;
            Rect compatibilityClose;
            Rect compatibilityList;
            float compatibilityRowHeight;
            float compatibilityRowGap;

            float itemHeight;
            float itemGap;
            float switchHitWidth;
            float switchHitHeight;
            float gearHitSize;
        };

        // Pure layout/state model for the Mobile Mod Loader UI. It has no SDL
        // or game dependency, so it can be unit tested on any platform.
        class Model
        {
        public:
            Model();

            void SetViewport( float width, float height );
            float GetWidth() const;
            float GetHeight() const;
            float GetScale() const;
            const Layout& GetLayout() const;

            void SetSection( Section section );
            Section GetSection() const;

            // Sidebar preference: expanded (false) -> compact (true). Width
            // animates with Update(); `immediate` applies it at once (startup).
            void SetSidebarCompact( bool compact, bool immediate = false );
            bool IsSidebarCompact() const;

            // Whether the per-mod dependency/hack/conflict button is shown
            // on mod cards. Persisted by the caller in ModLoader.ini.
            void SetModDependencyButtonVisible( bool visible );
            bool IsModDependencyButtonVisible() const;
            float GetSidebarWidth() const;
            float GetSidebarTransition() const; // 0 expanded .. 1 compact
            bool IsSidebarAnimating() const;
            void Update( float deltaSeconds );

            void SetItemCount( unsigned int count );
            unsigned int GetItemCount() const;

            // Optional category header rows (Hacks screen). `groupStarts`
            // lists the item indices that begin a new category; the layout
            // inserts a header and extra spacing before each of those items.
            // An empty list keeps the original uniform list layout.
            void SetListGroups( const std::vector< unsigned int >& groupStarts );
            unsigned int GetListGroupCount() const;
            Rect GetGroupHeaderRect( unsigned int groupIndex ) const;
            float GetListContentHeight() const;

            void SetScrollOffset( float offset );
            void ScrollBy( float delta );
            float GetScrollOffset() const;
            float GetMaxScroll() const;

            // Per-mod settings modal. `settingCount` is the number of rows the
            // caller has for the selected mod; rows are paged if they do not
            // fit on screen. While open it is modal: HitTest only reports its
            // own controls.
            void OpenSettings( int modIndex, unsigned int settingCount );
            void CloseSettings();
            bool IsSettingsOpen() const;
            int GetSettingsModIndex() const;
            unsigned int GetSettingsCount() const;
            unsigned int GetSettingsPage() const;
            void SetSettingsPage( unsigned int page );
            unsigned int GetSettingsPageCount() const;

            // Compatibility report / per-mod diagnostics modal. The report
            // revision identifies the snapshot of indices the rows belong to;
            // the UI closes or rebuilds the modal when it changes.
            void OpenCompatibilityReport( unsigned int rowCount,
                                          unsigned long long reportRevision );
            void OpenModDetail( int modIndex, unsigned int rowCount,
                                unsigned long long reportRevision );
            void CloseCompatibilityModal();
            bool IsCompatibilityModalOpen() const;
            CompatibilityModalKind GetCompatibilityModalKind() const;
            int GetCompatibilityModalModIndex() const;
            unsigned long long GetCompatibilityModalReportRevision() const;
            void SetCompatibilityModalReportRevision(
                unsigned long long reportRevision );
            unsigned int GetCompatibilityModalRowCount() const;
            float GetCompatibilityScrollOffset() const;
            void SetCompatibilityScrollOffset( float offset );
            float GetCompatibilityMaxScroll() const;
            float GetCompatibilityContentHeight() const;
            Rect GetCompatibilityRowRect( unsigned int index ) const;

            void SetAboutLicensesExpanded( bool expanded );
            bool IsAboutLicensesExpanded() const;

            Hit HitTest( float x, float y ) const;
            bool IsInList( float x, float y ) const;

            // Screen-space rectangle of an item, already scrolled.
            Rect GetItemRect( unsigned int index ) const;
            Rect GetItemSwitchRect( unsigned int index ) const;
            Rect GetItemGearRect( unsigned int index ) const;
            Rect GetItemDiagnosticRect( unsigned int index ) const;

            // Row index (0-based over the whole list) shown at `row` of the
            // current page, or -1 when the row is empty.
            int GetSettingsRowAt( unsigned int row ) const;

        private:
            void Recompute();
            void RecomputeSettings();
            void RecomputeCompatibilityModal();
            void RecomputeSidebar();
            void RecomputeListMetrics();

            Layout m_Layout;
            Section m_Section;
            unsigned int m_ItemCount;
            float m_ScrollOffset;

            std::vector< unsigned int > m_GroupStarts;
            std::vector< float > m_ItemOffsets;
            std::vector< float > m_GroupHeaderOffsets;
            float m_ListContentHeight;

            float m_SidebarExpandedWidth;
            float m_SidebarCompactWidth;
            float m_SidebarTransition; // 0 expanded .. 1 compact
            bool m_SidebarCompact;
            bool m_ModDependencyButtonVisible;

            bool m_SettingsOpen;
            int m_SettingsModIndex;
            unsigned int m_SettingsCount;
            unsigned int m_SettingsPage;
            unsigned int m_SettingsMaxRows;

            CompatibilityModalKind m_CompatibilityModal;
            int m_CompatibilityModIndex;
            unsigned int m_CompatibilityRowCount;
            unsigned long long m_CompatibilityReportRevision;
            float m_CompatibilityScrollOffset;
            float m_CompatibilityContentHeight;

            bool m_AboutLicensesExpanded;
        };
    }
}

#endif // MOBILE_MOD_LOADER_UI_MODEL_H
