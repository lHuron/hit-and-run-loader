# Lua 5.3.5 - embedded static library
#
# Official upstream sources (see COPYRIGHT). Plain ANSI C: no readline, no
# dlopen and no platform-specific flags, so it builds for Android ABIs and
# for the host alike.

add_library(mml-lua STATIC
    src/lapi.c
    src/lauxlib.c
    src/lbaselib.c
    src/lbitlib.c
    src/lcode.c
    src/lcorolib.c
    src/lctype.c
    src/ldblib.c
    src/ldebug.c
    src/ldo.c
    src/ldump.c
    src/lfunc.c
    src/lgc.c
    src/linit.c
    src/liolib.c
    src/llex.c
    src/lmathlib.c
    src/lmem.c
    src/loadlib.c
    src/lobject.c
    src/lopcodes.c
    src/loslib.c
    src/lparser.c
    src/lstate.c
    src/lstring.c
    src/lstrlib.c
    src/ltable.c
    src/ltablib.c
    src/ltm.c
    src/lundump.c
    src/lutf8lib.c
    src/lvm.c
    src/lzio.c
)

target_include_directories(mml-lua PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Lua 5.3 is C89 clean, but keep it out of the project's warning-as-error
# policy: it is upstream code that must stay byte-identical.
if(MSVC)
    target_compile_options(mml-lua PRIVATE /w)
else()
    target_compile_options(mml-lua PRIVATE -w)
endif()
