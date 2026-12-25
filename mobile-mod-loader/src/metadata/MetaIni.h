#ifndef MOBILE_MOD_LOADER_META_INI_H
#define MOBILE_MOD_LOADER_META_INI_H

#include <string>

#include "MobileModLoader.h"

namespace MobileModLoader
{
    // Maps the parsed Meta.ini onto our own metadata structure.
    //
    // The mapping is intentionally explicit and documented, because the
    // launcher's Meta.ini has no single canonical field for every value:
    //   name        [Miscellaneous] Name -> [Miscellaneous] Title ->
    //               [Description] Title -> [Miscellaneous] InternalName ->
    //               archive stem
    //   author      first [Author] Name (duplicates joined with ", ")
    //   version     [Miscellaneous] Version
    //   description [Miscellaneous] Description -> first [Description] Text
    //   internal    [Miscellaneous] InternalName
    //   commandLine [Miscellaneous] CommandLine
    //
    // Known declaration keys (case-insensitive, from any section, preserving
    // their file order): RequiredHack, OptionalHack, RequiredMod,
    // ConflictingMod, ConflictingHack, SupportedMod, RequiredFramework,
    // OptionalFramework, RequiredLauncher, UnsupportedLauncher, Exclusive,
    // ForceOverride, IgnoreConflicts, Main and Framework. These are stored in
    // ModMetadata::declarations. Unknown keys and future extension keys are
    // not declarations. A known key in [MobileModLoader] stays a regular
    // declaration from a non-[Miscellaneous] section.
    //
    // Missing fields are left empty: incomplete metadata is not an error.
    void ExtractMetadata( const class IniFile& ini,
                          const std::string& archiveStem,
                          ModMetadata& metadata );
}

#endif // MOBILE_MOD_LOADER_META_INI_H
