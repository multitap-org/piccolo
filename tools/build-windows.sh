#!/bin/bash
# Builds piccolo on Windows with MSYS2 (UCRT64, or CLANGARM64 on ARM64), plus
# librashader, and deploys it to %USERPROFILE%\piccolo with every DLL it needs
# from MSYS2. The steps of docs/compilation.md ("Windows (MSYS2)") in one go.
# Run from the MSYS2 UCRT64 shell, anywhere in the checkout:
#
#   tools/build-windows.sh                  Release, deployed
#   tools/build-windows.sh --deps           first install the packages (pacman)
#   tools/build-windows.sh --debug          piccolo-debug.exe, next to the normal one: optimized,
#                                           with debug information; it opens with its log window
#                                           and writes piccolo-debug.log, and a crash leaves
#                                           piccolo-debug.RPT with its stack (Dr. Mingw: not on ARM64)
#   tools/build-windows.sh --both           the normal build, then the --debug one
#   tools/build-windows.sh --test           also build and run the tests (ctest)
#   tools/build-windows.sh --no-librashader skip librashader (no Rust needed)
#   tools/build-windows.sh --no-update      build what's here, without pulling first
#
# The branch checked out is pulled first (fast-forward only) and its
# submodules follow it: what gets built is the current branch, up to date.
# Submodules being worked on (local commits or changed files) stay as they are.
#
# Submodules not checked out yet are fetched (the ones of compilation.md step
# 2).
#
# Environment, all optional:
#   PICCOLO_DIR  where to deploy (default $USERPROFILE/piccolo)
#   BUILD_DIR    CMake build folder (default local-builds/release, or local-builds/debug
#                   with --debug); not with --both
#
# The build copies piccolo.exe, lang/, layouts/, themes/, shaders/ and
# cores/test_libretro.dll to PICCOLO_DIR (also from a git worktree: running
# this script is asking for it). Saves, states, settings and cores already
# there are left alone. Then librashader.dll (MSYS2's Rust, the GNU target)
# goes next to it, and every DLL that ntldd resolves to MSYS2's bin folder
# (OpenSSL for piccolo.exe, the GCC runtime for librashader.dll) is copied
# too. vulkan-1.dll is not: the GPU driver's loader must win, and Windows
# looks in piccolo's folder first.

set -eu

build_type=Release
install_deps=0
debug=0
both=0
rest=()
run_tests=0
with_librashader=1
update=1
for arg in "$@"; do
    case "$arg" in
        --deps) install_deps=1 ;;
        --debug) debug=1 ;;
        --both) both=1; continue ;;
        --drmingw) debug=1 ;;   # its old name
        --test) run_tests=1 ;;
        --no-librashader) with_librashader=0 ;;
        --no-update) update=0 ;;
        -h|--help) sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "build-windows.sh: unknown option $arg (--help)" >&2; exit 1 ;;
    esac
    rest+=("$arg")
done

# --both: the normal build, then the debug one (its own program and build
# folder, the same place), each a run of this script.
if [ "$both" = 1 ]; then
    self="$(cd "$(dirname "$0")" && pwd -P)/$(basename "$0")"
    "$self" ${rest[@]+"${rest[@]}"}
    exec "$self" ${rest[@]+"${rest[@]}"} --debug --no-update
fi

case "${MSYSTEM:-}" in
    UCRT64|CLANGARM64) ;;
    *) echo "build-windows.sh: run it from the MSYS2 UCRT64 (or CLANGARM64) shell, not '${MSYSTEM:-none}'" >&2; exit 1 ;;
esac

# The debug build's crash reports: Dr. Mingw is x86 only.
drmingw=0
if [ "$debug" = 1 ] && [ "$MSYSTEM" = UCRT64 ]; then
    drmingw=1
fi

# The packages, the same list as docs/compilation.md step 1, for this
# environment (MINGW_PACKAGE_PREFIX: mingw-w64-ucrt-x86_64 or
# mingw-w64-clang-aarch64). Only -S --needed: never -Sy (MSYS2 doesn't
# support partial upgrades), and not -Syu either (an update of MSYS2 itself
# closes the shell): that one is left to the user.
if [ "$install_deps" = 1 ]; then
    if [ "$MSYSTEM" = CLANGARM64 ]; then
        compiler=clang
    else
        compiler=gcc
    fi
    packages="git"
    for package in $compiler cmake ninja vulkan-devel openssl ntldd; do
        packages="$packages $MINGW_PACKAGE_PREFIX-$package"
    done
    if [ "$with_librashader" = 1 ]; then
        packages="$packages $MINGW_PACKAGE_PREFIX-rust"
    fi
    if [ "$drmingw" = 1 ]; then
        packages="$packages $MINGW_PACKAGE_PREFIX-drmingw"
    fi
    echo "== packages (pacman)"
    # shellcheck disable=SC2086 # packages is a list
    if ! pacman -S --needed --noconfirm $packages; then
        echo "build-windows.sh: pacman failed; update MSYS2 first with pacman -Syu (until nothing is left), then run this again" >&2
        exit 1
    fi
fi

for tool in git cmake ninja ntldd cygpath; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        echo "build-windows.sh: $tool not found (tools/build-windows.sh --deps, or docs/compilation.md step 1)" >&2
        exit 1
    fi
done
# Vulkan's headers and loader (the vulkan-devel group): without them CMake
# only says "Could NOT find Vulkan (missing: Vulkan_INCLUDE_DIR)". The loader
# can be there without the headers (another package pulls it in).
if [ ! -f "${MINGW_PREFIX:?}/include/vulkan/vulkan.h" ]; then
    echo "build-windows.sh: no Vulkan headers ($MINGW_PREFIX/include/vulkan/vulkan.h): pacman -S --needed $MINGW_PACKAGE_PREFIX-vulkan-headers (or tools/build-windows.sh --deps)" >&2
    exit 1
fi
if ! ls "$MINGW_PREFIX"/lib/libvulkan*.dll.a >/dev/null 2>&1; then
    echo "build-windows.sh: no Vulkan loader ($MINGW_PREFIX/lib/libvulkan*.dll.a): pacman -S --needed $MINGW_PACKAGE_PREFIX-vulkan-loader (or tools/build-windows.sh --deps)" >&2
    exit 1
fi

if [ "$drmingw" = 1 ] && [ ! -f "$MINGW_PREFIX/include/exchndl.h" ]; then
    echo "build-windows.sh: no Dr. Mingw: pacman -S --needed $MINGW_PACKAGE_PREFIX-drmingw (or tools/build-windows.sh --deps --debug)" >&2
    exit 1
fi

cd "$(dirname "$0")/.."
src_dir=$(pwd -P)
cd "$src_dir"   # the real path: entered through a symlink, CMake would see other paths and rebuild everything

# The branch checked out, brought up to date first: fast-forwarded to its
# upstream, never merged or rebased. A detached HEAD or a branch with no
# upstream is built as it is. When the pull moved the checkout the script
# starts again, since the pull may have changed the script itself.
if [ "$update" = 1 ] && [ -z "${MULTITAP_BUILD_UPDATED:-}" ]; then
    branch=$(git symbolic-ref -q --short HEAD || true)
    if [ -z "$branch" ]; then
        echo "== no branch checked out (detached HEAD): built as it is"
    elif ! git rev-parse -q --verify "@{upstream}" >/dev/null 2>&1; then
        echo "== $branch has no upstream branch: built as it is"
    else
        echo "== updating $branch"
        before=$(git rev-parse HEAD)
        if ! git pull --ff-only; then
            echo "build-windows.sh: couldn't fast-forward $branch (no network, local commits that diverged, or changed files in the way). Fix that, or --no-update to build what's here" >&2
            exit 1
        fi
        if [ "$(git rev-parse HEAD)" != "$before" ]; then
            MULTITAP_BUILD_UPDATED=1 exec "$src_dir/tools/build-windows.sh" "$@"
        fi
    fi
fi

# The URLs the submodules are fetched from, back from .gitmodules: a checkout
# whose .git/config points them at local folders can't fetch the missing
# ones (git refuses the file transport for submodules). Checked-out
# submodules keep their commit and branch.
git submodule sync -q

# The submodules of compilation.md step 2, only the ones not checked out yet
# (no .git in their folder): one already there may be on a branch being
# worked on, and `git submodule update` would move it back to the pinned
# commit.
submodules="deps/SDL deps/imgui deps/libretro-common deps/libsamplerate
    deps/gamemode deps/miniz deps/7zip deps/enet deps/monocypher deps/qrcodegen deps/beacon
    deps/piccolo-shaders deps/piccolo-shaders-legacy
    deps/common/hosts-common deps/common/multitap-net deps/common/frontends-common
    deps/common/retroui deps/libretro/host-libretro deps/libretro/frontend-libretro
    deps/libdatachannel"
missing=""
for submodule in $submodules; do
    if [ ! -e "$submodule/.git" ]; then
        missing="$missing $submodule"
    fi
done
if [ -n "$missing" ]; then
    echo "== submodules:$missing"
    # shellcheck disable=SC2086 # missing is a list
    git submodule update --init --recursive $missing
fi
# Their own submodules (libdatachannel's plog, usrsctp, libjuice...): when a
# pin moves, the new commit's submodules start out not checked out. Only the
# ones missing ('-' in git submodule status); nobody works inside those.
for submodule in $submodules; do
    if [ -f "$submodule/.gitmodules" ] && git -C "$submodule" submodule status --recursive | grep -q '^-'; then
        echo "== submodules of $submodule"
        git -C "$submodule" submodule update --init --recursive
    fi
done
# Without --recursive: its own submodules are only its tests.
if [ "$with_librashader" = 1 ] && [ ! -e deps/librashader/.git ]; then
    echo "== submodule: deps/librashader"
    git submodule update --init deps/librashader
fi
# The Test libretro core's nested submodules have SSH URLs: over HTTPS, so no
# GitHub SSH key is needed.
if [ ! -e deps/test-libretro/.git ]; then
    echo "== submodule: deps/test-libretro"
    git -c url."https://github.com/".insteadOf="git@github.com:" \
        submodule update --init --recursive --checkout deps/test-libretro
fi

# The submodules already checked out follow the updated branch, fast-forward
# only as well. One on a branch is pulled like the checkout above. One on a
# detached HEAD moves to the commit the branch pins, when that commit is ahead
# of it and no file in it is changed. Anything else (local commits, changed
# files, a branch with no upstream) is being worked on and stays as it is.
if [ "$update" = 1 ]; then
    git submodule status | while read -r state path _; do
        case "$state" in
            -*) continue ;; # not checked out
        esac
        sub_branch=$(git -C "$path" symbolic-ref -q --short HEAD || true)
        if [ -n "$sub_branch" ]; then
            if git -C "$path" rev-parse -q --verify "@{upstream}" >/dev/null 2>&1; then
                git -C "$path" pull -q --ff-only ||
                    echo "   $path: couldn't fast-forward $sub_branch, left as it is"
            fi
            continue
        fi
        case "$state" in
            +*) ;;
            *) continue ;; # already at the pinned commit
        esac
        pinned=$(git rev-parse "HEAD:$path")
        git -C "$path" cat-file -e "$pinned^{commit}" 2>/dev/null || git -C "$path" fetch -q || true
        if git -C "$path" merge-base --is-ancestor HEAD "$pinned" 2>/dev/null &&
            git -C "$path" diff --quiet HEAD; then
            echo "== submodule: $path -> $(git -C "$path" rev-parse --short "$pinned")"
            git -c url."https://github.com/".insteadOf="git@github.com:" \
                submodule update --recursive -- "$path"
        else
            echo "   $path: not at the pinned commit and being worked on, left as it is"
        fi
    done
fi

if [ "$with_librashader" = 1 ]; then
    if ! command -v cargo >/dev/null 2>&1; then
        echo "build-windows.sh: cargo not found: pacman -S --needed \${MINGW_PACKAGE_PREFIX}-rust (or --no-librashader)" >&2
        exit 1
    fi
fi

if [ -z "${PICCOLO_DIR:-}" ] && [ -z "${USERPROFILE:-}" ]; then
    echo "build-windows.sh: USERPROFILE isn't set: set PICCOLO_DIR to the folder to deploy to" >&2
    exit 1
fi
piccolo_dir=${PICCOLO_DIR:-${USERPROFILE:-}/piccolo}
piccolo_dir=$(cygpath -u "$piccolo_dir")
if [ "$debug" = 1 ]; then
    # Optimized: a game has to run at full speed while it's tested.
    build_type=RelWithDebInfo
    build_dir=${BUILD_DIR:-local-builds/debug}
else
    build_dir=${BUILD_DIR:-local-builds/release}
fi
warnings_as_errors=OFF   # GCC -O2 gives harmless ones; CI has them on
with_drmingw=OFF
if [ "$drmingw" = 1 ]; then
    with_drmingw=ON
fi
# The static C/C++ runtime (CI passes the same flags on both environments).
static_flags="-static -static-libgcc -static-libstdc++"

echo "== piccolo: $build_type in $build_dir, deployed to $piccolo_dir"
# Building the tests takes a while: only with --test.
build_tests=OFF
if [ "$run_tests" = 1 ]; then
    build_tests=ON
fi
cmake -S . -B "$build_dir" -G Ninja \
    -DMULTITAP_BUILD_TESTS="$build_tests" \
    -DCMAKE_BUILD_TYPE="$build_type" \
    -DMULTITAP_WARNINGS_AS_ERRORS="$warnings_as_errors" \
    -DMULTITAP_DRMINGW="$with_drmingw" \
    -DMULTITAP_PICCOLO_DIR="$(cygpath -m "$piccolo_dir")" \
    -DMULTITAP_COPY_FROM_WORKTREE=ON \
    -DCMAKE_EXE_LINKER_FLAGS="$static_flags" \
    -DCMAKE_SHARED_LINKER_FLAGS="$static_flags" \
    -DCMAKE_MODULE_LINKER_FLAGS="$static_flags"
cmake --build "$build_dir"

if [ "$run_tests" = 1 ]; then
    echo "== tests"
    ctest --test-dir "$build_dir" --output-on-failure
fi

if [ "$with_librashader" = 1 ]; then
    echo "== librashader (the first build takes a few minutes)"
    RUSTFLAGS="-C target-feature=+crt-static" CARGO_TARGET_DIR="$src_dir/local-builds/librashader" \
        cargo build --manifest-path deps/librashader/Cargo.toml -p librashader-capi \
        --release --locked --no-default-features --features runtime-vulkan
    mkdir -p "$piccolo_dir"   # a first install: the build may not have made it yet
    cp -u local-builds/librashader/release/librashader_capi.dll "$piccolo_dir/librashader.dll"
    cp -u deps/librashader/LICENSE.md "$piccolo_dir/librashader-LICENSE.md"
fi

# Every DLL resolved to MSYS2's bin folder, three passes so the DLLs just
# copied are followed too.
echo "== MSYS2 DLLs"
msys_bin=$(cygpath -w "$MSYSTEM_PREFIX/bin")
cd "$piccolo_dir"
program=piccolo.exe
if [ "$debug" = 1 ]; then
    program=piccolo-debug.exe
fi
binaries=$program
if [ -f librashader.dll ]; then
    binaries="$binaries librashader.dll"
fi
for pass in 1 2 3; do
    # shellcheck disable=SC2086 # binaries is a list
    ntldd -R $binaries | grep -iF "$msys_bin" | grep -iv 'vulkan-1\.dll' |
        sed -n 's/.*=> \(.*\) (0x[0-9a-fA-F]*)$/\1/p' |
        while IFS= read -r dll; do
            cp -vu "$(cygpath -u "$dll")" .
        done
done

# Run from piccolo's folder its own DLLs win: anything still resolved to
# MSYS2's bin folder is missing.
# shellcheck disable=SC2086
missing=$(ntldd -R $binaries | grep -iF "$msys_bin" | grep -iv 'vulkan-1\.dll' || true)
if [ -n "$missing" ]; then
    echo "build-windows.sh: still loaded from MSYS2, not copied:" >&2
    echo "$missing" >&2
    exit 1
fi

echo "== done: $(cygpath -w "$piccolo_dir")\\$program"
