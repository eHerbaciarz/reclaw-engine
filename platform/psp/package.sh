#!/bin/bash
# reclaw-psp.zip: PSP/GAME/RECLAW/ for the memory card (no game data).
# Usage: platform/psp/package.sh <build dir> <out dir>
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BUILD="$1"; OUT="$2"
[ -f "$BUILD/EBOOT.PBP" ] || { echo "usage: $0 <build dir> <out dir> (no $BUILD/EBOOT.PBP)"; exit 1; }
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
STAGE="$OUT/psp-stage"; PKG="$STAGE/PSP/GAME/RECLAW"
rm -rf "$STAGE"; mkdir -p "$PKG"
cp -r "$BUILD/reclaw/." "$PKG/"
rm -rf "$PKG/music"   # the 8 MB soundfont is not used on this console
cp "$BUILD/EBOOT.PBP" "$PKG/"
"$REPO/scripts/make_reclaw_tree.sh" "$PKG"
cp "$HERE/README.txt" "$STAGE/"
rm -f "$OUT/reclaw-psp.zip"
(cd "$STAGE" && zip -qr "$OUT/reclaw-psp.zip" .)
rm -rf "$STAGE"
echo "$OUT/reclaw-psp.zip"
