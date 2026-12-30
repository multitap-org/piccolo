#!/bin/sh
# The cores piccolo's browser build has, read from the cores repository:
# every core whose core.cfg has web=<pad> (the touch gamepad its page shows,
# multitap-pad.js: gb or snes). Adding a core to Play is a change to the
# cores repository's main only (Andrés, 2026-12-08): its web recipe and
# web=, nothing here.
#
#   web/web-cores.sh            one core per line, in the start page's order
#   web/web-cores.sh <core>     that core's  name|pad|systems|category|text|file
#
# Order: main cores first, then legacy, then experimental, each by name.
# text: core.cfg web_text=, a key of the page's strings for the card's line
# instead of the systems (piccobots: web_demo_description).
# category: the one group of the start page that has the core: non_free
# (free=false), heavy (web_heavy=true: it needs a fast device), else its type=
# (main, legacy, experimental).
# file: the core's file name without _libretro, its name in a netplay room.
#
# MULTITAP_WEB_CORES="mgba-link sameboy": only those of them, to try a few
# (web.yml's only_cores). Never set for a build that is published.
#
# The cores repository: MULTITAP_CORES_DIR (CI: its main, checked out next to
# this one), or deps/cores.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
cores_dir=${MULTITAP_CORES_DIR:-$here/../deps/cores}
if [ ! -d "$cores_dir/cores" ]; then
    echo "web/web-cores.sh: no cores repository at $cores_dir (git submodule update --init deps/cores, or MULTITAP_CORES_DIR)" >&2
    exit 1
fi

cfg_get() {
    sed -n "s/^$2=//p" "$1" | head -n 1
}

if [ $# -eq 1 ]; then
    cfg="$cores_dir/cores/$1/core.cfg"
    [ -f "$cfg" ] || { echo "web/web-cores.sh: no core $1" >&2; exit 1; }
    category=$(cfg_get "$cfg" type)
    [ "$(cfg_get "$cfg" web_heavy)" != true ] || category=heavy
    [ "$(cfg_get "$cfg" free)" != false ] || category=non_free
    # systems= has a '|' between its systems, which is this line's separator.
    systems=$(cfg_get "$cfg" systems | sed 's/|/, /g')
    printf '%s|%s|%s|%s|%s|%s\n' "$(cfg_get "$cfg" name)" "$(cfg_get "$cfg" web)" "$systems" \
        "${category:-main}" "$(cfg_get "$cfg" web_text)" "$(cfg_get "$cfg" file)"
    exit 0
fi

for cfg in "$cores_dir"/cores/*/core.cfg; do
    pad=$(cfg_get "$cfg" web)
    [ -n "$pad" ] || continue
    if [ -n "${MULTITAP_WEB_CORES:-}" ]; then
        case " $MULTITAP_WEB_CORES " in
            *" $(basename "$(dirname "$cfg")") "*) ;;
            *) continue ;;
        esac
    fi
    case "$(cfg_get "$cfg" type)" in
        legacy) rank=2 ;;
        experimental) rank=3 ;;
        *) rank=1 ;;
    esac
    printf '%s\t%s\t%s\n' "$rank" "$(cfg_get "$cfg" name | tr 'A-Z' 'a-z')" "$(basename "$(dirname "$cfg")")"
done | sort -t "$(printf '\t')" -k1,1n -k2,2 | cut -f 3
