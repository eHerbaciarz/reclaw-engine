#!/bin/bash
# reclaw-wii.zip: apps/reclaw/ for the memory card (no game data).
# Usage: platform/wii/package.sh <build dir> <out dir>
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/../.." && pwd)"
BUILD="$1"; OUT="$2"
[ -f "$BUILD/boot.dol" ] || { echo "usage: $0 <build dir> <out dir> (no $BUILD/boot.dol)"; exit 1; }
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
STAGE="$OUT/wii-stage"; PKG="$STAGE/apps/reclaw"
rm -rf "$STAGE"; mkdir -p "$PKG"
cp -r "$BUILD/reclaw/." "$PKG/"
rm -rf "$PKG/music"   # the 8 MB soundfont is not used on this console
cp "$BUILD/boot.dol" "$HERE/meta.xml" "$HERE/icon.png" "$PKG/"
"$REPO/scripts/make_reclaw_tree.sh" "$PKG"
cp "$HERE/README.txt" "$STAGE/"
rm -f "$OUT/reclaw-wii.zip"
(cd "$STAGE" && zip -qr "$OUT/reclaw-wii.zip" .)
rm -rf "$STAGE"
echo "$OUT/reclaw-wii.zip"
