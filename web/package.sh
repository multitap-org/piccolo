#!/bin/sh
# Packs the browser build into the folder and zip that deploy by unzipping
# on any static server (docs/wasm.md, web/page/README.txt):
#
#   for core in <web/package.sh's cores>; do web/build-core.sh $core && web/build.sh $core; done
#   web/package.sh
#
# Python 3 generates the page's translation bundle from Piccolo's catalogs.
#
# The look is piccolo's websites' (web/site/README.txt): get-piccolo.app's
# assets/v1 fetched into _site/v1 (SITE_ASSETS_URL to change where from;
# web/site/v1 when the fetch fails), the start page's sites bar and footer
# filled in from it. PICCOLO_WEB_CHANNEL (stable or dev, default dev) goes
# into the pages: dev shows a DEV pill with the commit.
#
# With PICCOLETTO=<a piccoletto checkout> whose web/build.sh ran, piccoletto
# goes in too, as piccoletto/ (its page, its module; the shared scripts and
# sw.js are the same ones, at the top).
#     -> web/build/dist/piccolo-<version>-web/      (the folder)
#        web/build/dist/piccolo-<version>-web.zip   (the same, zipped)
#
# Layout (all paths relative):
#   index.html                 choose the emulator (it lists every core below)
#   _site/v1/                  piccolo's websites' shared look (site.css, fonts, bar, footer)
#   sameboy/ snes9x/ ...       piccolo with that core linked in: index.html, piccolo.js/.wasm/.data
#   wasm.sha256                every core's piccolo.wasm and its hash (the build proof's program)
#   piccoletto/                piccoletto (PICCOLETTO=...): index.html, piccoletto-page.js,
#                              manifest.webmanifest, icons, piccoletto.js/.wasm
#   piccolo-page.js            the page's scripts, with piccolo-files.js (the FILES panel)
#   piccolo-text.js            page localization, with piccolo-web-strings.js from Piccolo's catalogs
#   multitap-page.js multitap-storage.js   frontends-common's web/: the start, the folder on OPFS
#   sw.js                      the service worker (frontends-common's: COOP/COEP where the server
#                              can't send them, offline cache)
#   manifest.webmanifest icon-*.png   installable (PWA)
#   .htaccess _headers nginx.conf.example README.txt
#   LICENSES/                  piccolo's and every library's and core's license

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
build="$here/build"
cores="sameboy snes9x piccobots gearboy gearsystem geargrafx gearlynx beetle-pce beetle-wswan beetle-ngp beetle-vb dosbox-pure"   # index.html links each one

for core in $cores; do
    if [ ! -f "$build/wasm/$core/piccolo.wasm" ]; then
        echo "web/package.sh: no browser build in $build/wasm/$core (run web/build.sh $core first)" >&2
        exit 1
    fi
done
version_header="$build/wasm/sameboy/generated/piccolo_version.h"
version=$(sed -n 's/.*PICCOLO_VERSION "\(.*\)".*/\1/p' "$version_header")
name="piccolo-$version-web"
dist="$build/dist/$name"

rm -rf "$dist" "$build/dist/$name.zip"
mkdir -p "$dist/LICENSES"

cp "$here/page/index.html" "$here/page/piccolo-page.js" "$here/page/piccolo-files.js" "$here/page/piccolo-gl-state.js" \
   "$here/page/piccolo-text.js" \
   "$here/page/manifest.webmanifest" \
   "$here/page/.htaccess" "$here/page/_headers" "$here/page/nginx.conf.example" "$here/page/README.txt" "$dist/"
python3 "$here/make-strings.py" > "$dist/piccolo-web-strings.js"
# The page's shared half (frontends-common's web/: the start, the folder on
# OPFS, the service worker), shared with piccoletto's page.
cp "$root/deps/common/frontends-common/web/multitap-page.js" "$root/deps/common/frontends-common/web/multitap-storage.js" \
   "$root/deps/common/frontends-common/web/multitap-pad.js" \
   "$root/deps/common/frontends-common/web/sw.js" "$dist/"
for size in 32 128 512; do
    cp "$root/assets/branding/png/piccolo-icon-$size.png" "$dist/icon-$size.png"
done
for core in $cores; do
    mkdir -p "$dist/$core"
    cp "$here/page/core.html" "$dist/$core/index.html"
    cp "$build/wasm/$core/piccolo.js" "$build/wasm/$core/piccolo.wasm" "$build/wasm/$core/piccolo.data" "$dist/$core/"
done
# Every core's piccolo.wasm with its SHA-256: a release's proof that it's
# official hashes this list (release.yml's exe_sha256 for web), and a page
# hands it over when its own piccolo.wasm is on it (frontends-common
# net_build.h, web/multitap-page.js).
(cd "$dist" && for core in $cores; do sha256sum "$core/piccolo.wasm"; done) > "$dist/wasm.sha256"

# The shared look, of this day (or the committed copy without the network).
site_copy="$build/site-assets"
SITE_ASSETS_URL=${SITE_ASSETS_URL:-https://get-piccolo.app/assets/v1}
rm -rf "$site_copy"
if SITE_ASSETS_URL="$SITE_ASSETS_URL" "$here/site/fetch-site-assets.sh" "$site_copy"; then
    echo "web/package.sh: the sites' look from $SITE_ASSETS_URL"
else
    echo "web/package.sh: can't fetch $SITE_ASSETS_URL: the committed copy (web/site/v1)"
    rm -rf "$site_copy"
    cp -r "$here/site/v1" "$site_copy"
fi
mkdir -p "$dist/_site"
cp -r "$site_copy" "$dist/_site/v1"
"$here/site/sync-snippets.sh" "$dist/_site/v1" "$dist/index.html"

# The pages' placeholders: each core's name, the channel and the commit.
channel=${PICCOLO_WEB_CHANNEL:-dev}
commit=$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo unknown)
for core in $cores; do
    case "$core" in
        sameboy) core_name=SameBoy; pad=gb ;;
        snes9x)  core_name=Snes9x; pad=snes ;;
        piccobots) core_name=piccobots; pad=snes ;;
        # drhelius's cores: two buttons plus START / SELECT (RUN, OPTION ...),
        # the Game Boy's pad.
        gearboy)    core_name=Gearboy; pad=gb ;;
        gearsystem) core_name=Gearsystem; pad=gb ;;
        geargrafx)  core_name=Geargrafx; pad=gb ;;
        gearlynx)   core_name=Gearlynx; pad=gb ;;
        beetle-pce)   core_name="Beetle PCE"; pad=gb ;;
        beetle-ngp)   core_name="Beetle NeoPop"; pad=gb ;;
        # WonderSwan's X and Y pads, the Virtual Boy's two d-pads and L / R,
        # DOS: the pad with the most buttons.
        beetle-wswan) core_name="Beetle WonderSwan"; pad=snes ;;
        beetle-vb)    core_name="Beetle VB"; pad=snes ;;
        dosbox-pure)  core_name="DOSBox Pure"; pad=snes ;;
        *)       core_name=$core; pad=snes ;;
    esac
    # @PAD@: the touch gamepad's buttons (multitap-pad.js: gb or snes).
    sed -i "s/@CORE_NAME@/$core_name/g; s/@PAD@/$pad/g" "$dist/$core/index.html"
    # The start page's card says whether the core is free and its type
    # (core.cfg), for SHOW: NON-FREE / OLDER VERSIONS / EXPERIMENTAL, the
    # same switches as TOOLS > CORES.
    cfg="$root/deps/cores/cores/$core/core.cfg"
    free=$(sed -n 's/^free=//p' "$cfg" | head -n 1)
    type=$(sed -n 's/^type=//p' "$cfg" | head -n 1)
    sed -i "s|<a class=\"core panel\" href=\"$core/\">|<a class=\"core panel\" href=\"$core/\" data-free=\"${free:-true}\" data-type=\"${type:-main}\">|" \
        "$dist/index.html"
done
for page in "$dist/index.html" "$dist"/*/index.html; do
    sed -i "s/@CHANNEL@/$channel/g; s/@COMMIT@/$commit/g" "$page"
done

# Licenses: piccolo, our libraries, the third-party ones linked in, the core.
cp "$root/LICENSE" "$dist/LICENSES/piccolo.txt"
cp "$root/deps/common/hosts-common/LICENSE" "$dist/LICENSES/hosts-common.txt"
cp "$root/deps/common/multitap-net/LICENSE" "$dist/LICENSES/multitap-net.txt"
cp "$root/deps/common/frontends-common/LICENSE" "$dist/LICENSES/frontends-common.txt"
cp "$root/deps/common/retroui/LICENSE" "$dist/LICENSES/retroui.txt"
cp "$root/deps/libretro/host-libretro/LICENSE" "$dist/LICENSES/host-libretro.txt"
cp "$root/deps/libretro/frontend-libretro/LICENSE" "$dist/LICENSES/frontend-libretro.txt"
cp "$root/deps/SDL/LICENSE.txt" "$dist/LICENSES/SDL.txt"
cp "$root/deps/imgui/LICENSE.txt" "$dist/LICENSES/imgui.txt"
cp "$root/deps/libsamplerate/COPYING" "$dist/LICENSES/libsamplerate.txt"
cp "$root/deps/miniz/LICENSE" "$dist/LICENSES/miniz.txt"
cp "$root/deps/7zip/DOC/License.txt" "$dist/LICENSES/7zip.txt"
cp "$root/deps/enet/LICENSE" "$dist/LICENSES/enet.txt"
# Nayuki's QR Code generator has its MIT license in the source file's header.
sed -n '1,/\*\//p' "$root/deps/qrcodegen/c/qrcodegen.c" > "$dist/LICENSES/qrcodegen.txt"
cp "$root/deps/monocypher/LICENCE.md" "$dist/LICENSES/monocypher.txt"
cp "$build/cores/sameboy-LICENSE" "$dist/LICENSES/SameBoy.txt"
cp "$build/cores/snes9x-LICENSE" "$dist/LICENSES/Snes9x.txt"
cp "$build/cores/piccobots-LICENSE" "$dist/LICENSES/piccobots.txt"
cp "$build/cores/gearboy-LICENSE" "$dist/LICENSES/Gearboy.txt"
cp "$build/cores/gearsystem-LICENSE" "$dist/LICENSES/Gearsystem.txt"
cp "$build/cores/geargrafx-LICENSE" "$dist/LICENSES/Geargrafx.txt"
cp "$build/cores/gearlynx-LICENSE" "$dist/LICENSES/Gearlynx.txt"
cp "$build/cores/beetle-pce-LICENSE" "$dist/LICENSES/Beetle PCE.txt"
cp "$build/cores/beetle-wswan-LICENSE" "$dist/LICENSES/Beetle WonderSwan.txt"
cp "$build/cores/beetle-ngp-LICENSE" "$dist/LICENSES/Beetle NeoPop.txt"
cp "$build/cores/beetle-vb-LICENSE" "$dist/LICENSES/Beetle VB.txt"
cp "$build/cores/dosbox-pure-LICENSE" "$dist/LICENSES/DOSBox Pure.txt"

# piccoletto, when there's a build of it.
PICCOLETTO=${PICCOLETTO:-}
if [ -n "$PICCOLETTO" ]; then
    if [ ! -f "$PICCOLETTO/web/build/wasm/piccoletto.wasm" ]; then
        echo "web/package.sh: no browser build in $PICCOLETTO/web/build/wasm (run its web/build.sh first)" >&2
        exit 1
    fi
    mkdir -p "$dist/piccoletto"
    cp "$PICCOLETTO"/web/page/* "$dist/piccoletto/"   # its page, its scripts (piccoletto-shell.js...), the manifest
    cp "$PICCOLETTO/web/build/wasm/piccoletto.js" "$PICCOLETTO/web/build/wasm/piccoletto.wasm" "$dist/piccoletto/"
    for size in 32 128 512; do
        cp "$PICCOLETTO/assets/branding/png/piccoletto-icon-$size.png" "$dist/piccoletto/icon-$size.png"
    done
    cp "$PICCOLETTO/LICENSE" "$dist/LICENSES/piccoletto.txt"
fi

(cd "$build/dist" && zip -qr9 "$name.zip" "$name")
echo "web/package.sh: $dist"
echo "web/package.sh: $build/dist/$name.zip ($(du -k "$build/dist/$name.zip" | cut -f1) KB)"
