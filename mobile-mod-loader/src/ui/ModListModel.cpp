#include "ModListModel.h"

#include "../Localization.h"
#include "util/PathUtils.h"

#include <algorithm>

namespace MobileModLoader
{
    namespace Ui
    {
        namespace
        {
            std::string DisplayName( const ModInfo& info )
            {
                return info.metadata.name.empty() ? info.fileName : info.metadata.name;
            }

            bool CompareName( const ModInfo* a, const ModInfo* b )
            {
                const std::string left = PathUtils::ToLowerAscii( DisplayName( *a ) );
                const std::string right = PathUtils::ToLowerAscii( DisplayName( *b ) );
                if( left != right )
                {
                    return left < right;
                }
                return PathUtils::ToLowerAscii( a->fileName ) <
                       PathUtils::ToLowerAscii( b->fileName );
            }

            bool CompareAuthor( const ModInfo* a, const ModInfo* b )
            {
                const std::string left = PathUtils::ToLowerAscii( a->metadata.author );
                const std::string right = PathUtils::ToLowerAscii( b->metadata.author );
                if( left != right )
                {
                    return left < right;
                }
                return CompareName( a, b );
            }

            bool CompareFile( const ModInfo* a, const ModInfo* b )
            {
                return PathUtils::ToLowerAscii( a->fileName ) <
                       PathUtils::ToLowerAscii( b->fileName );
            }

            bool Matches( const ModInfo& info, Filter filter )
            {
                switch( filter )
                {
                case Filter::Enabled:
                    return info.valid && info.enabled;
                case Filter::All:
                default:
                    return true;
                }
            }
        }

        ModListModel::ModListModel()
            : m_Filter( Filter::All ),
              m_Sort( Sort::Name )
        {
        }

        void ModListModel::SetSource( const ModManager& mods )
        {
            m_All.clear();
            m_All.insert( m_All.end(), mods.GetMods().begin(), mods.GetMods().end() );
            m_All.insert( m_All.end(), mods.GetInvalidMods().begin(), mods.GetInvalidMods().end() );
            Rebuild();
        }

        void ModListModel::SetSource( const std::vector< ModInfo >& mods )
        {
            m_All = mods;
            Rebuild();
        }

        Filter ModListModel::GetFilter() const
        {
            return m_Filter;
        }

        void ModListModel::SetFilter( Filter filter )
        {
            m_Filter = filter;
            Rebuild();
        }

        void ModListModel::CycleFilter()
        {
            m_Filter = m_Filter == Filter::All ? Filter::Enabled : Filter::All;
            Rebuild();
        }

        Sort ModListModel::GetSort() const
        {
            return m_Sort;
        }

        void ModListModel::SetSort( Sort sort )
        {
            m_Sort = sort;
            Rebuild();
        }

        void ModListModel::CycleSort()
        {
            switch( m_Sort )
            {
            case Sort::Name:   m_Sort = Sort::Author; break;
            case Sort::Author: m_Sort = Sort::File; break;
            case Sort::File:
            default:           m_Sort = Sort::Name; break;
            }
            Rebuild();
        }

        const std::vector< const ModInfo* >& ModListModel::GetVisible() const
        {
            return m_Visible;
        }

        unsigned int ModListModel::GetTotalCount() const
        {
            unsigned int count = 0;
            for( std::size_t i = 0; i < m_All.size(); ++i )
            {
                if( m_All[ i ].valid )
                {
                    ++count;
                }
            }
            return count;
        }

        unsigned int ModListModel::GetEnabledCount() const
        {
            unsigned int count = 0;
            for( std::size_t i = 0; i < m_All.size(); ++i )
            {
                if( m_All[ i ].valid && m_All[ i ].enabled )
                {
                    ++count;
                }
            }
            return count;
        }

        unsigned int ModListModel::GetErrorCount() const
        {
            unsigned int count = 0;
            for( std::size_t i = 0; i < m_All.size(); ++i )
            {
                if( !m_All[ i ].valid )
                {
                    ++count;
                }
            }
            return count;
        }

        const char* ModListModel::FilterLabel( Filter filter )
        {
            switch( filter )
            {
            case Filter::Enabled:
                return Localization::FromSpanish( "HABILITADOS" );
            case Filter::All:
            default:
                return Localization::FromSpanish( "TODOS" );
            }
        }

        const char* ModListModel::SortLabel( Sort sort )
        {
            switch( sort )
            {
            case Sort::Author:
                return Localization::FromSpanish( "AUTOR" );
            case Sort::File:
                return Localization::FromSpanish( "ARCHIVO" );
            case Sort::Name:
            default:
                return Localization::FromSpanish( "NOMBRE" );
            }
        }

        void ModListModel::Rebuild()
        {
            m_Visible.clear();
            for( std::size_t i = 0; i < m_All.size(); ++i )
            {
                if( Matches( m_All[ i ], m_Filter ) )
                {
                    m_Visible.push_back( &m_All[ i ] );
                }
            }

            switch( m_Sort )
            {
            case Sort::Author:
                std::sort( m_Visible.begin(), m_Visible.end(), CompareAuthor );
                break;
            case Sort::File:
                std::sort( m_Visible.begin(), m_Visible.end(), CompareFile );
                break;
            case Sort::Name:
            default:
                std::sort( m_Visible.begin(), m_Visible.end(), CompareName );
                break;
            }
        }
    }
}
