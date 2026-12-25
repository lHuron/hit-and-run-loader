#!/usr/bin/env bash
# Build and run the Mobile Mod Loader host tests without the game, RAD,
# Android SDK or SDL. The loader sources compiled here are the same desktop
# subset documented in tests/test_mod_loader.cpp: Android-only UI renderer
# and UI shell sources are excluded.
#
# Usage (from any directory):
#   bash mobile-mod-loader/tests/run_host_tests.sh
#
# Environment overrides: CXX, CC, AR and TMPDIR.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
MML="${ROOT}/mobile-mod-loader"
LUA="${MML}/third_party/lua-5.3.5"
BUILD="$(mktemp -d "${TMPDIR:-/tmp}/mml-host-tests.XXXXXX")"
trap 'rm -rf "${BUILD}"' EXIT

CXX="${CXX:-g++}"
CC="${CC:-cc}"
AR="${AR:-ar}"
CXXFLAGS=(-std=c++11 -Wall -Wextra -Werror -pthread)
LINKFLAGS=(-pthread)
case "$(uname -s)" in
    Linux*) LINKFLAGS+=(-ldl) ;;
esac
if [[ "$(uname -o 2>/dev/null || true)" == "Android" ]]; then
    LINKFLAGS+=(-llog)
fi

mkdir -p "${BUILD}/obj"

status=0

echo "[host-tests] Checking hack ID literals..."
if ! python3 - "${ROOT}" <<'PY'
import re
import sys
from pathlib import Path

root = Path(sys.argv[1])
functions = {
    "IsBuiltinHackEnabled",
    "IsHackRequestedByEnabledMod",
    "GetBuiltinHackBoolOption",
    "GetBuiltinHackIntOption",
    "GetBuiltinHackFloatOption",
    "GetBuiltinHackOption",
    "SetBuiltinHackEnabled",
    "SetBuiltinHackOption",
}

# Production code only: tests and third-party/build trees are not scanned.
scan_roots = [
    root / "code",
    root / "libs" / "sim",
    root / "mobile-mod-loader" / "src",
    root / "mobile-mod-loader" / "include",
]
suffixes = {".cpp", ".h", ".hpp", ".cc", ".cxx"}
token_re = re.compile(
    r"""
      //[^\n]*
    | /\*.*?\*/
    | R"(?P<rdelim>[^()\\\s]*)\((?s:.*?)\)(?P=rdelim)"
    | "(?:\\.|[^"\\])*"
    | '(?:\\.|[^'\\])*'
    | [A-Za-z_][A-Za-z0-9_]*
    | [0-9](?:[0-9A-Za-z_.]|[eEpP][+-])*
    | ::|->|\+\+|--|&&|\|\||<<|>>|<=|>=|==|!=|\+=|-=|\*=|/=|%=|&=|\|=|\^=|\?\?
    | [^\s]
    """,
    re.VERBOSE | re.DOTALL,
)

def token_kind(text):
    if text.startswith("//") or text.startswith("/*"):
        return "comment"
    if text.startswith("R\"") or text.startswith("\"") or text.startswith("'"):
        return "string"
    if re.match(r"[A-Za-z_]", text):
        return "ident"
    return "punct"

violations = []
for scan_root in scan_roots:
    if not scan_root.is_dir():
        continue
    for path in sorted(scan_root.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in suffixes:
            continue
        source = path.read_text(encoding="utf-8", errors="replace")
        tokens = []
        line = 1
        cursor = 0
        for match in token_re.finditer(source):
            line += source.count("\n", cursor, match.start())
            token = match.group(0)
            kind = token_kind(token)
            if kind != "comment":
                tokens.append((kind, token, line))
            line += token.count("\n")
            cursor = match.end()
        for index in range(len(tokens) - 2):
            kind, name, token_line = tokens[index]
            if kind != "ident" or name not in functions:
                continue
            if tokens[index + 1][0] != "punct" or tokens[index + 1][1] != "(":
                continue
            if tokens[index + 2][0] == "string":
                relative = path.relative_to(root).as_posix()
                violations.append(
                    f"{relative}:{token_line}: raw string literal passed to "
                    f"{name}: {tokens[index + 2][1]}"
                )

if violations:
    for violation in violations:
        print(violation)
    print("Use the constants from ModHackIds.h instead of raw hack ID literals.")
    sys.exit(1)

print("[host-tests] Hack ID literal check: OK")
PY
then
    echo "[host-tests] HACK ID LITERAL CHECK FAILED"
    status=1
fi

echo "[host-tests] Compiling Lua 5.3.5..."
lua_objects=()
lua_index=0
for source in "${LUA}/src/"*.c; do
    base="$(basename "${source}")"
    if [[ "${base}" == "lua.c" || "${base}" == "luac.c" ]]; then
        continue
    fi
    object="${BUILD}/obj/lua_${lua_index}.o"
    "${CC}" -std=c99 -O2 -I"${LUA}/src" -c "${source}" -o "${object}"
    lua_objects+=("${object}")
    lua_index=$((lua_index + 1))
done
"${AR}" rcs "${BUILD}/libmml-lua.a" "${lua_objects[@]}"

echo "[host-tests] Compiling Mobile Mod Loader sources..."
loader_objects=()
loader_index=0
while IFS= read -r source; do
    object="${BUILD}/obj/mml_${loader_index}.o"
    "${CXX}" "${CXXFLAGS[@]}" \
        -I"${MML}/include" -I"${MML}/src" -I"${LUA}/src" \
        -c "${source}" -o "${object}"
    loader_objects+=("${object}")
    loader_index=$((loader_index + 1))
done < <(find "${MML}/src" -type f -name '*.cpp' \
    ! -path "${MML}/src/ui/BitmapFont.cpp" \
    ! -path "${MML}/src/ui/ModLoaderUi.cpp" \
    ! -path "${MML}/src/ui/UiRenderer.cpp" | sort)

echo "[host-tests] Building test binaries..."
"${CXX}" "${CXXFLAGS[@]}" \
    -I"${MML}/include" -I"${MML}/src" -I"${LUA}/src" \
    "${MML}/tests/test_mod_loader.cpp" \
    "${loader_objects[@]}" "${BUILD}/libmml-lua.a" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_mod_loader"
"${CXX}" "${CXXFLAGS[@]}" \
    -I"${MML}/include" -I"${MML}/src" -I"${LUA}/src" \
    "${MML}/tests/test_lua_runtime.cpp" \
    "${loader_objects[@]}" "${BUILD}/libmml-lua.a" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_lua_runtime"

# Engine-side hack parsers are standalone host-testable as long as the small
# Pure3D platform type header and loader API are on the include path.
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    -c "${ROOT}/code/modhacks/hacks/CustomShopSupportHack.cpp" \
    -o "${BUILD}/obj/CustomShopSupportHack.o"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    -c "${ROOT}/code/modhacks/hacks/CustomLimitsHack.cpp" \
    -o "${BUILD}/obj/CustomLimitsHack.o"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    -c "${ROOT}/code/modhacks/hacks/AspectRatioSupportHack.cpp" \
    -o "${BUILD}/obj/AspectRatioSupportHack.o"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    -c "${ROOT}/code/modhacks/hacks/HUDMapPositionHack.cpp" \
    -o "${BUILD}/obj/HUDMapPositionHack.o"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    "${MML}/tests/test_aspect_ratio_support.cpp" \
    "${BUILD}/obj/AspectRatioSupportHack.o" \
    "${loader_objects[@]}" "${BUILD}/libmml-lua.a" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_aspect_ratio_support"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    "${MML}/tests/test_hud_map_position.cpp" \
    "${BUILD}/obj/HUDMapPositionHack.o" \
    "${BUILD}/obj/AspectRatioSupportHack.o" \
    "${loader_objects[@]}" "${BUILD}/libmml-lua.a" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_hud_map_position"
"${CXX}" "${CXXFLAGS[@]}" \
    -DRAD_LINUX -DRAD_RELEASE \
    -I"${ROOT}/code" -I"${ROOT}/libs/pure3d" \
    -I"${MML}/include" -I"${MML}/src" \
    "${MML}/tests/test_custom_shop_support.cpp" \
    "${BUILD}/obj/CustomShopSupportHack.o" \
    "${BUILD}/obj/CustomLimitsHack.o" \
    "${loader_objects[@]}" "${BUILD}/libmml-lua.a" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_custom_shop_support"

# VideoTextureSupport playback/lifecycle logic is tested against mock
# Pure3D/PDDI types and a deterministic fake decoder. The mock include
# directory must come before the real headers because it provides standalone
# replacements for p3d/pddi/ModFfmpegCodec/MobileModLoader/ModHack.
"${CXX}" "${CXXFLAGS[@]}" \
    -I"${MML}/tests/mock_video" -I"${ROOT}/code" -I"${MML}/include" \
    "${MML}/tests/test_video_texture_support.cpp" \
    "${ROOT}/code/modhacks/hacks/VideoTextureSupportHack.cpp" \
    "${LINKFLAGS[@]}" -o "${BUILD}/test_video_texture_support"

# Optional real FFmpeg Bink decoder test. Enabled when both an FFmpeg build
# tree with static libraries and a .rmv sample are available.
ffmpeg_test_ready=0
if [[ -n "${MML_FFMPEG_BUILD:-}" && -n "${MML_VIDEO_RMV:-}" ]]; then
    ff_libs=(
        "${MML_FFMPEG_BUILD}/libswscale/libswscale.a"
        "${MML_FFMPEG_BUILD}/libswresample/libswresample.a"
        "${MML_FFMPEG_BUILD}/libavformat/libavformat.a"
        "${MML_FFMPEG_BUILD}/libavcodec/libavcodec.a"
        "${MML_FFMPEG_BUILD}/libavutil/libavutil.a"
    )
    ff_libs_ok=1
    for ff_lib in "${ff_libs[@]}"; do
        if [[ ! -f "${ff_lib}" ]]; then
            ff_libs_ok=0
            break
        fi
    done
    if [[ "${ff_libs_ok}" -eq 1 ]]; then
        echo "[host-tests] Building test_video_decoder (real FFmpeg)..."
        if "${CXX}" "${CXXFLAGS[@]}" \
            -I"${ROOT}/code" -I"${MML_FFMPEG_BUILD}" \
            "${MML}/tests/test_video_decoder.cpp" \
            "${ROOT}/code/modhacks/hacks/ModFfmpegCodec.cpp" \
            "${ff_libs[@]}" "${LINKFLAGS[@]}" -lm -lz \
            -o "${BUILD}/test_video_decoder"; then
            ffmpeg_test_ready=1
        else
            echo "[host-tests] REAL FFMPEG TEST BUILD FAILED"
            status=1
        fi
    else
        echo "[host-tests] test_video_decoder skipped: FFmpeg static libraries not found under MML_FFMPEG_BUILD"
    fi
else
    echo "[host-tests] test_video_decoder skipped: set MML_FFMPEG_BUILD and MML_VIDEO_RMV"
fi

echo "[host-tests] Running test_mod_loader..."
if ! "${BUILD}/test_mod_loader"; then
    status=1
fi

echo "[host-tests] Running test_lua_runtime..."
if ! "${BUILD}/test_lua_runtime"; then
    status=1
fi

echo "[host-tests] Running test_aspect_ratio_support..."
if ! "${BUILD}/test_aspect_ratio_support"; then
    status=1
fi

echo "[host-tests] Running test_hud_map_position..."
if ! "${BUILD}/test_hud_map_position"; then
    status=1
fi

echo "[host-tests] Running test_custom_shop_support..."
if ! "${BUILD}/test_custom_shop_support"; then
    status=1
fi

echo "[host-tests] Running test_video_texture_support..."
if ! "${BUILD}/test_video_texture_support"; then
    status=1
fi

if [[ "${ffmpeg_test_ready}" -eq 1 ]]; then
    echo "[host-tests] Running test_video_decoder (real FFmpeg)..."
    if ! "${BUILD}/test_video_decoder" "${MML_VIDEO_RMV}"; then
        status=1
    fi
fi

if [[ "${status}" -ne 0 ]]; then
    echo "[host-tests] FAILED"
else
    echo "[host-tests] OK"
fi

exit "${status}"
