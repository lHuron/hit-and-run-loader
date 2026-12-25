#ifndef MOBILE_MOD_LOADER_LUA_FILE_SYSTEM_H
#define MOBILE_MOD_LOADER_LUA_FILE_SYSTEM_H

//=============================================================================
// VFS backed file access for the Lua bridge.
//
// Only virtual game paths are reachable ("/GameData/..." or plain paths).
// The device file system is never touched, and "/UserData/" (saves) is not
// exposed. Per-mod Resources access is not available yet: GetModPath() is
// empty until the VFS provides a mod namespace.
//=============================================================================

#include "LuaBridge.h"

#include <memory>

namespace MobileModLoader
{
    class BaseGameFileSystem;
    class VfsSnapshot;

    namespace Lua
    {
        class VfsLuaFileSystem : public LuaFileSystem
        {
        public:
            // `baseFiles` is optional; when present ReadFile/Exists fall back
            // to original game files (loose/RCF) after the mod VFS.
            explicit VfsLuaFileSystem(
                const std::shared_ptr< const VfsSnapshot >& snapshot,
                const std::shared_ptr< BaseGameFileSystem >& baseFiles =
                    std::shared_ptr< BaseGameFileSystem >() );

            bool Exists( const std::string& path, bool fileOnly,
                         bool directoryOnly ) const;
            bool ReadFile( const std::string& path,
                           std::string& contents ) const;
            bool GetDirectoryEntries(
                const std::string& path,
                std::vector< std::pair< std::string, bool > >& entries ) const;

        private:
            // Splits a virtual path into an optional mod namespace and a
            // normalized path. modFileName empty = merged game VFS.
            bool Normalize( const std::string& path, std::string& modFileName,
                            std::string& normalized ) const;

            std::shared_ptr< const VfsSnapshot > m_Snapshot;
            std::shared_ptr< BaseGameFileSystem > m_BaseFiles;
        };
    }
}

#endif // MOBILE_MOD_LOADER_LUA_FILE_SYSTEM_H
