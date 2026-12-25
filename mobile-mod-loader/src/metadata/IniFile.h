#ifndef MOBILE_MOD_LOADER_INI_FILE_H
#define MOBILE_MOD_LOADER_INI_FILE_H

#include <string>
#include <vector>

namespace MobileModLoader
{
    // Tolerant INI reader, modelled after the Meta.ini files used by the
    // Lucas launcher: duplicate sections and keys are preserved, section and
    // key lookups are case-insensitive, and malformed lines are ignored
    // instead of aborting the whole file.
    class IniFile
    {
    public:
        struct Entry
        {
            std::string section;
            std::string key;
            std::string value;
            // 0-based index of the section header this entry belongs to.
            // Repeated sections ("[Setting]" twice) get different indexes,
            // which lets consumers see where one block ends and the next
            // begins.
            unsigned int sectionIndex;
        };

        void Parse( const std::string& text );

        bool HasSection( const std::string& section ) const;

        // First matching value, or an empty string when absent.
        std::string GetValue( const std::string& section, const std::string& key ) const;

        // All matching values, in file order.
        std::vector< std::string > GetValues( const std::string& section,
                                             const std::string& key ) const;

        const std::vector< Entry >& GetEntries() const;

    private:
        std::vector< Entry > m_Entries;
    };
}

#endif // MOBILE_MOD_LOADER_INI_FILE_H
