#ifndef MODHACKS_BUGFIXESHACK_H
#define MODHACKS_BUGFIXESHACK_H

//=============================================================================
// Bug Fixes hack
//
// Reads BugFixes.ini from the enabled mods (via MobileModLoader) and exposes
// the enabled switches by key. A missing file or key leaves the original
// engine behaviour untouched. Cache is refreshed when the published content
// revision changes.
//=============================================================================

class BugFixesHack
{
public:
    static bool IsEnabled( const char* key );
};

#endif // MODHACKS_BUGFIXESHACK_H
