#!/bin/sh
# Builds piccolo for the browser (WebAssembly, Emscripten + SDL3, WebGL 2
# through the OpenGL ES path). See docs/wasm.md.
#
#   web/build-core.sh [core]   -> web/build/cores/<core>_libretro_emscripten.a
#   web/build.sh [core]        -> web/build/wasm/<core>/piccolo.{js,wasm,data}, the core linked in
#
# core: sameboy (the default) or another of web/web-cores.sh's (core.cfg web=
# in the cores repository). Every core uses one build
# folder (web/build/piccolo): piccolo compiles once, and each further core only
# compiles the file with the core's name and links again. The result is copied
# to the core's own folder.
#
# Needs Emscripten in the environment (emcc on PATH), the version CI pins:
#   git clone https://github.com/emscripten-core/emsdk ~/emsdk
#   ~/emsdk/emsdk install 6.0.13 && ~/emsdk/emsdk activate 6.0.13
#   . ~/emsdk/emsdk_env.sh
#
# One build, with pthreads (SharedArrayBuffer): the page needs the COOP/COEP
# headers, or coi-serviceworker where the server can't send them.
#
# Steps: the strings generator for this machine (piccolo's build runs it, and
# a cross build can't run what it builds; same as android/build-apk.sh), then
# piccolo with emcmake.
#
# Overridable from the environment:
#   BUILD_TYPE   CMake build type (default Release)
#   CORE_ARCHIVE the core's static archive (default: <core>'s, from web/build-core.sh)
#   CORE_CONSOLES  how many of the link cable's consoles the page can run, 1 to 4
#                (default: core.cfg web_consoles=, or 1). The core is linked once per console
#   CORE_FILE    the file name it answers to (default: core.cfg file= + _libretro.so,
#                the desktop's name, e.g. mednafen_pce_libretro.so)

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
build="$here/build"
core=${1:-sameboy}
host_build="$build/host"
wasm_build="$build/piccolo"   # shared by every core (see the top)
wasm_out="$build/wasm/$core"
BUILD_TYPE=${BUILD_TYPE:-Release}
CORE_ARCHIVE=${CORE_ARCHIVE:-$build/cores/${core}_libretro_emscripten.a}
core_cfg="${MULTITAP_CORES_DIR:-$root/deps/cores}/cores/$core/core.cfg"
if [ -z "${CORE_FILE:-}" ]; then
    file=$(sed -n 's/^file=//p' "$core_cfg" 2>/dev/null | head -n 1)
    CORE_FILE=${file:-$core}_libretro.so
fi
if [ -z "${CORE_CONSOLES:-}" ]; then
    CORE_CONSOLES=$(sed -n 's/^web_consoles=//p' "$core_cfg" 2>/dev/null | head -n 1)
    CORE_CONSOLES=${CORE_CONSOLES:-1}
fi
case "$CORE_CONSOLES" in
    [1-4]) ;;
    *) echo "web/build.sh: $core: 1 to 4 consoles, not '$CORE_CONSOLES' (web_consoles=)" >&2; exit 1 ;;
esac
if [ ! -f "$CORE_ARCHIVE" ]; then
    echo "web/build.sh: no core archive at $CORE_ARCHIVE (run web/build-core.sh $core first)" >&2
    exit 1
fi

if ! command -v emcmake >/dev/null 2>&1; then
    echo "web/build.sh: emcmake not found; source emsdk_env.sh first (see the top of this script)" >&2
    exit 1
fi

# The strings generator, built for this machine. SDL_UNIX_CONSOLE_BUILD:
# nothing here opens a window, so SDL needn't find X11 / Wayland development
# packages on the build machine (CI runners; same as android/build-apk.sh).
# No core downloader: the generator needs none, and frontend-libretro stops
# configuring when it's asked for without libcurl's headers (5b7f1e4).
cmake -S "$root" -B "$host_build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DMULTITAP_BUILD_TESTS=OFF \
    -DMULTITAP_GPU_VULKAN=OFF -DMULTITAP_PICCOLO_DIR= -DSDL_UNIX_CONSOLE_BUILD=ON -DMULTITAP_CORE_UPDATER=OFF >/dev/null
cmake --build "$host_build" --target multitap_strings_generator
generator=$(find "$host_build" -type f -name multitap_strings_generator | head -n 1)

# Vulkan's headers only (no library): frontends-common's headers still name
# Vulkan types with Vulkan off (its *_none.cpp stubs), and Emscripten has no
# vulkan.h. The system's headers (Vulkan-Headers, which the desktop build
# needs anyway), seen through a folder that holds nothing else, so no other
# system header leaks into the wasm build.
vulkan_headers=${VULKAN_HEADERS:-/usr/include}
if [ ! -f "$vulkan_headers/vulkan/vulkan.h" ]; then
    echo "web/build.sh: no vulkan/vulkan.h in $vulkan_headers (install the Vulkan headers or set VULKAN_HEADERS)" >&2
    exit 1
fi
vulkan_include="$build/vulkan-include"
mkdir -p "$vulkan_include"
ln -sfn "$vulkan_headers/vulkan" "$vulkan_include/vulkan"
ln -sfn "$vulkan_headers/vk_video" "$vulkan_include/vk_video"

# The link cable's consoles (src/app/app_second.h). A core keeps its console in
# global variables, and a page can't load it a second time as the desktop
# does, so it is linked once per console. The core as one object, then a
# copy for consoles 2, 3 and 4 with console<N>_ before every name it defines.
core_copies=""
if [ "$CORE_CONSOLES" -gt 1 ]; then
    whole="$build/cores/$core-whole.o"
    "$(em-config LLVM_ROOT)/wasm-ld" -r --whole-archive "$CORE_ARCHIVE" -o "$whole"
    console=2
    while [ "$console" -le "$CORE_CONSOLES" ]; do
        copy="$build/cores/$core-console$console.o"
        python3 "$root/deps/libretro/host-libretro/tools/linked_core_copy.py" "$whole" "console${console}_" "$copy"
        core_copies="${core_copies:+$core_copies;}$copy"
        console=$((console + 1))
    done
fi

# piccolo. -pthread on every file: a threaded wasm needs all its objects
# built with atomics (SDL's own build adds it with SDL_PTHREADS).
emcmake cmake -S "$root" -B "$wasm_build" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DCMAKE_C_FLAGS="-pthread" -DCMAKE_CXX_FLAGS="-pthread -isystem $vulkan_include" \
    -DSDL_PTHREADS=ON \
    -DMULTITAP_GPU_VULKAN=OFF -DMULTITAP_BUILD_TESTS=OFF -DMULTITAP_PICCOLO_DIR= \
    -DMULTITAP_STRINGS_GENERATOR="$generator" \
    -DPICCOLO_LINKED_CORE="$CORE_ARCHIVE" -DPICCOLO_LINKED_CORE_FILE="$CORE_FILE" \
    -DPICCOLO_LINKED_CORE_COPIES="$core_copies"
cmake --build "$wasm_build" --target piccolo

mkdir -p "$wasm_out"
cp "$wasm_build/piccolo.js" "$wasm_build/piccolo.wasm" "$wasm_build/piccolo.data" "$wasm_out/"

echo "web/build.sh: $wasm_out/piccolo.js + piccolo.wasm"
