#ifndef MOBILE_MOD_LOADER_MOD_LIST_MODEL_H
#define MOBILE_MOD_LOADER_MOD_LIST_MODEL_H

#include "MobileModLoader.h"

#include <vector>

namespace MobileModLoader
{
    namespace Ui
    {
        enum class Filter
        {
            All,
            Enabled
        };

        enum class Sort
        {
            Name,
            Author,
            File
        };

        // View model for the MODS list: applies the selected filter and sort
        // order over a snapshot of ModManager data. Pure C++, no SDL.
        class ModListModel
        {
        public:
            ModListModel();

            void SetSource( const ModManager& mods );
            void SetSource( const std::vector< ModInfo >& mods );

            Filter GetFilter() const;
            void SetFilter( Filter filter );
            void CycleFilter();

            Sort GetSort() const;
            void SetSort( Sort sort );
            void CycleSort();

            const std::vector< const ModInfo* >& GetVisible() const;

            unsigned int GetTotalCount() const;   // valid mods
            unsigned int GetEnabledCount() const; // valid + enabled
            unsigned int GetErrorCount() const;   // invalid mods

            static const char* FilterLabel( Filter filter );
            static const char* SortLabel( Sort sort );

        private:
            void Rebuild();

            std::vector< ModInfo > m_All;
            std::vector< const ModInfo* > m_Visible;
            Filter m_Filter;
            Sort m_Sort;
        };
    }
}

#endif // MOBILE_MOD_LOADER_MOD_LIST_MODEL_H
