#!/bin/sh
# Packs the browser build into the folder and zip that deploy by unzipping
# on any static server (docs/wasm.md, web/page/README.txt):
#
#   for core in $(web/web-cores.sh); do web/build-core.sh $core && web/build.sh $core; done
#   web/package.sh
#
# The cores are the cores repository's (web/web-cores.sh: every core.cfg with
# web=), and so are their cards on the start page: name, systems, free, type.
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
#   piccolo-page.js            the page's scripts, with piccolo-files.js and piccolo-settings.js (the sidebar's FILES and SETTINGS) piccolo-quick.js (the QUICK MENU) and piccolo-hud.js (the HUD)
#   piccolo-text.js            page localization, with piccolo-web-strings.js from Piccolo's catalogs
#   multitap-page.js .css multitap-storage.js   frontends-common's web/: the start and the base look, the folder on OPFS
#   multitap-pad.js .css, multitap-sidebar.js .css, multitap-hud.js .css   frontends-common's too: the touch pad, the sidebar, the HUD
#   sw.js                      the service worker (frontends-common's: COOP/COEP where the server
#                              can't send them, offline cache)
#   manifest.webmanifest icon-*.png   installable (PWA)
#   .htaccess _headers nginx.conf.example README.txt
#   LICENSES/                  piccolo's and every library's and core's license

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
build="$here/build"
cores=$("$here/web-cores.sh")   # index.html gets a card for each one

for core in $cores; do
    if [ ! -f "$build/wasm/$core/piccolo.wasm" ]; then
        echo "web/package.sh: no browser build in $build/wasm/$core (run web/build.sh $core first)" >&2
        exit 1
    fi
done
version_header="$build/piccolo/generated/piccolo_version.h"
version=$(sed -n 's/.*PICCOLO_VERSION "\(.*\)".*/\1/p' "$version_header")
name="piccolo-$version-web"
dist="$build/dist/$name"

rm -rf "$dist" "$build/dist/$name.zip"
mkdir -p "$dist/LICENSES"

cp "$here/page/index.html" "$here/page/piccolo-page.js" "$here/page/piccolo-files.js" "$here/page/piccolo-settings.js" "$here/page/piccolo-quick.js" "$here/page/piccolo-hud.js" "$here/page/piccolo-gl-state.js" \
   "$here/page/piccolo-text.js" \
   "$here/page/manifest.webmanifest" \
   "$here/page/.htaccess" "$here/page/_headers" "$here/page/nginx.conf.example" "$here/page/README.txt" "$dist/"
python3 "$here/make-strings.py" > "$dist/piccolo-web-strings.js"
# The page's shared half (frontends-common's web/: the start, the folder on
# OPFS, the touch pad, the sidebar, the service worker), shared with piccoletto's page.
cp "$root"/deps/common/frontends-common/web/multitap-*.js "$root"/deps/common/frontends-common/web/multitap-*.css \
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
# The start page and every core's page carry the sites bar.
"$here/site/sync-snippets.sh" "$dist/_site/v1" "$dist/index.html" $(for core in $cores; do echo "$dist/$core/index.html"; done)

# The pages' placeholders: each core's name, the channel and the commit.
channel=${PICCOLO_WEB_CHANNEL:-dev}
commit=$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo unknown)
# Each core's page (its name, its touch pad) and its card on the start page,
# from core.cfg (web/web-cores.sh). The card says whether the core is free
# and its type, for SHOW: NON-FREE / OLDER VERSIONS / EXPERIMENTAL, the same
# switches as TOOLS > CORES; its line is the systems, or the strings key in
# web_text=.
cards="$build/cards.html"
: > "$cards"
for core in $cores; do
    IFS='|' read -r core_name pad systems free type text <<EOF_CORE
$("$here/web-cores.sh" "$core")
EOF_CORE
    # @PAD@: the touch gamepad's buttons (multitap-pad.js: gb or snes).
    sed -i "s/@CORE_NAME@/$core_name/g; s/@PAD@/$pad/g" "$dist/$core/index.html"
    if [ -n "$text" ]; then
        line="<span data-i18n=\"$text\"></span>"
    else
        line="<span>$(echo "$systems" | sed 's/|/, /g')</span>"
    fi
    echo "    <a class=\"core panel\" href=\"$core/\" data-free=\"${free:-true}\" data-type=\"${type:-main}\"><div><b>$core_name</b>$line</div><span class=\"go\" data-i18n=\"web_play\"></span></a>" >> "$cards"
done
sed -i "/<!-- cores: web\/package.sh -->/r $cards" "$dist/index.html"
rm -f "$cards"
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
for core in $cores; do
    core_name=$("$here/web-cores.sh" "$core" | cut -d '|' -f 1)
    cp "$build/cores/$core-LICENSE" "$dist/LICENSES/$core_name.txt"
done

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
    # Its page says the channel and piccoletto's own commit (its DEV pill), not piccolo's.
    piccoletto_commit=$(git -C "$PICCOLETTO" rev-parse --short HEAD 2>/dev/null || echo unknown)
    sed -i "s/@CHANNEL@/$channel/g; s/@COMMIT@/$piccoletto_commit/g" "$dist/piccoletto/index.html"
fi

(cd "$build/dist" && zip -qr9 "$name.zip" "$name")
echo "web/package.sh: $dist"
echo "web/package.sh: $build/dist/$name.zip ($(du -k "$build/dist/$name.zip" | cut -f1) KB)"
