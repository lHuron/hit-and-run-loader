# Mobile Mod Loader - own build target
#
# Kept dependency-free on purpose: on Android it only links liblog, on desktop
# it falls back to stderr. Game/RAD headers must never be required by this
# target; platform adapters will live in src/platform/ when they are added.

add_library(mobile-mod-loader STATIC
    src/MobileModLoader.cpp
    src/Localization.cpp
    src/Log.cpp
    src/util/PathUtils.cpp
    src/util/Sha256.cpp
    src/archive/LspaArchive.cpp
    src/hacks/HackSettings.cpp
    src/lua/LuaRuntime.cpp
    src/lua/LuaState.cpp
    src/lua/LuaAPI.cpp
    src/lua/LuaBridge.cpp
    src/lua/LuaRedirect.cpp
    src/lua/LuaFileSystem.cpp
    src/lua/LuaModContext.cpp
    src/compat/CapabilityRegistry.cpp
    src/compat/CompatibilityEngine.cpp
    src/compat/FrameMath.cpp
    src/compat/HackRegistry.cpp
    src/compat/JointCompatibility.cpp
    src/compat/JointCompatibilityController.cpp
    src/rad/RadSource.cpp
    src/rewards/RewardScript.cpp
    src/rewards/RewardValidator.cpp
    src/rewards/RewardCatalog.cpp
    src/rewards/RewardComposer.cpp
    src/rewards/RewardCapacity.cpp
    src/rewards/StableRewardId.cpp
    src/rewards/RewardSaveSerializer.cpp
    src/rewards/RewardSaveValidator.cpp
    src/rewards/RewardSaveRecovery.cpp
    src/rewards/RewardSaveStore.cpp
    src/rewards/RewardSidecar.cpp
    src/saves/CustomSaveDataStore.cpp
    src/saves/CustomSaveData.cpp
    src/metadata/IniFile.cpp
    src/metadata/MetaIni.cpp
    src/mods/ModScanner.cpp
    src/mods/ModManager.cpp
    src/mods/ModContent.cpp
    src/settings/ModSettings.cpp
    src/settings/ModConfiguration.cpp
    src/vfs/BaseGameFiles.cpp
    src/vfs/VirtualFileSystem.cpp
    src/vfs/VfsSnapshot.cpp
    src/vfs/ModContentRegistry.cpp
    src/ui/UiModel.cpp
    src/ui/PointerController.cpp
    src/ui/ModListModel.cpp
    src/ui/CompatibilityViewModel.cpp
    src/ui/HackListModel.cpp
    src/ui/TextLayout.cpp
)

target_include_directories(mobile-mod-loader
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

# Lua 5.3.5 (official sources, MIT). Kept as its own static library so the
# interpreter stays isolated from the loader code.
add_subdirectory(third_party/lua-5.3.5)
target_link_libraries(mobile-mod-loader PRIVATE mml-lua)

find_package(Threads REQUIRED)
target_link_libraries(mobile-mod-loader PUBLIC Threads::Threads)

if(ANDROID)
    # The graphical UI is Android-only (SDL2). On desktop the module still
    # builds without SDL and Initialize() simply skips the UI.
    target_sources(mobile-mod-loader PRIVATE
        src/ui/BitmapFont.cpp
        src/ui/UiRenderer.cpp
        src/ui/ModLoaderUi.cpp
    )
    target_compile_definitions(mobile-mod-loader PRIVATE MML_HAS_SDL_UI=1)
    target_link_libraries(mobile-mod-loader PUBLIC log ${SDL_LIBRARY})
endif()

# Unit tests are opt-in so the game build stays unchanged. They can also be
# compiled directly with g++ (see tests/test_mod_loader.cpp).
option(MOBILE_MOD_LOADER_BUILD_TESTS "Build Mobile Mod Loader unit tests" OFF)
if(MOBILE_MOD_LOADER_BUILD_TESTS)
    add_executable(mobile-mod-loader-tests tests/test_mod_loader.cpp)
    target_link_libraries(mobile-mod-loader-tests PRIVATE mobile-mod-loader Threads::Threads)
    target_include_directories(mobile-mod-loader-tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )

    add_executable(mobile-mod-loader-lua-tests tests/test_lua_runtime.cpp)
    target_link_libraries(mobile-mod-loader-lua-tests PRIVATE mobile-mod-loader)
    target_include_directories(mobile-mod-loader-lua-tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
    )
endif()
