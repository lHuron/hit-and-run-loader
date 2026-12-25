#ifndef MOBILE_MOD_LOADER_HACK_REGISTRY_H
#define MOBILE_MOD_LOADER_HACK_REGISTRY_H

#include <map>
#include <string>
#include <vector>

namespace MobileModLoader
{
    // What the current build can do with one launcher hack.
    enum class CapabilityStatus
    {
        Supported,
        Partial,
        Unsupported,
        // Meaningless on this platform (for example a Direct3D9-only hack on
        // an Android GLES2 build). It is not a missing feature.
        NotApplicable
    };

    // One hack reached while resolving a mod's RequiredHack list.
    struct HackRequirement
    {
        HackRequirement()
            : status( CapabilityStatus::Unsupported ), direct( false )
        {
        }

        std::string id;         // canonical lowercase id
        std::string declaredAs; // token written in Meta.ini (direct only)
        std::string parent;     // direct hack that pulled it in ("" if direct)
        CapabilityStatus status;
        bool direct;
    };

    // Closure of a mod's RequiredHack list: direct hacks first, then their
    // dependencies. Never contains duplicates.
    struct HackResolution
    {
        std::vector< HackRequirement > requirements;
        std::vector< std::string > cycles; // "a -> b -> a"

        const HackRequirement* Find( const std::string& id ) const;
    };

    // Catalog of launcher hacks known to this port plus the dependency graph
    // declared by the original launcher metadata (RequiredHack entries).
    //
    // Unknown hacks are Unsupported by default: the port never assumes that a
    // hack works just because a mod names it.
    class HackRegistry
    {
    public:
        struct Entry
        {
            Entry()
                : status( CapabilityStatus::Unsupported ),
                  builtin( false ),
                  enabledByDefault( false ),
                  visibleInHacksTab( false ),
                  displayOrder( -1 )
            {
            }

            std::string id;
            CapabilityStatus status;
            std::string reason; // why the status (platform limitation, ...)
            // Human-readable text for the UI. Empty when unknown: callers
            // fall back to the id/reason instead of inventing copy.
            std::string title;
            std::string description;
            std::vector< std::string > requiredHacks;
            // Launcher built-in hacks (the selectable Hacks tab categories).
            // Unlike RequiredHack entries, these are enabled by the user in
            // ModLoader.ini and apply without a mod providing config files.
            std::string category;
            bool builtin;
            bool enabledByDefault;
            // Hacks-tab presentation metadata. Visibility and ordering live
            // in the catalog so the UI does not keep a separate fixed list.
            bool visibleInHacksTab;
            int displayOrder;
        };

        // Built-in catalog (real launcher hacks).
        static const HackRegistry& GetInstance();

        // An empty registry, so tests can add their own entries.
        HackRegistry();

        void Add( const Entry& entry );
        void AddAlias( const std::string& alias, const std::string& canonical );

        // Alias-resolved, lowercase id.
        std::string Canonical( const std::string& id ) const;

        // Descriptor for a hack (alias-resolved), or NULL when not described.
        const Entry* Find( const std::string& id ) const;

        // All entries sorted by id. Used by the Hacks screen.
        std::vector< Entry > GetEntries() const;

        CapabilityStatus GetStatus( const std::string& id ) const;

        // Empty for hacks without a descriptor or without a documented reason.
        std::string GetReason( const std::string& id ) const;

        // Transitive closure with cycle detection and de-duplication.
        HackResolution Resolve( const std::vector< std::string >& declared ) const;

    private:
        static HackRegistry BuildBuiltin();

        void Visit( const std::string& id, const std::string& parent,
                    const std::string& declaredAs, bool direct,
                    std::vector< std::string >& stack,
                    std::map< std::string, bool >& visiting,
                    std::map< std::string, bool >& added,
                    HackResolution& out ) const;

        std::map< std::string, Entry > m_Entries;
        std::map< std::string, std::string > m_Aliases;
    };

    // Canonical, alias-resolved lowercase ID from the built-in catalog.
    std::string CanonicalHackId( const std::string& id );
}

#endif // MOBILE_MOD_LOADER_HACK_REGISTRY_H
