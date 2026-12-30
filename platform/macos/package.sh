#!/bin/bash
# macOS package: ReClaw.app for arm64 and x86_64
#   ReClaw.app/Contents/MacOS/reclaw      the engine
#   ReClaw.app/Contents/Frameworks/         SDL2 libraries (from Homebrew, relinked)
#   ReClaw.app/Contents/Resources/          bundled files (ASSETS.ZIP, fonts, ...)
# No game data: on its first start the game creates ~/Documents/ReClaw/ with
# data/ ... for CLAW.REZ from the player's own copy.
# Usage: platform/macos/package.sh <build dir with openclaw> <out dir>
# MACOSX_DEPLOYMENT_TARGET: oldest macOS of the package (default 14.0)
# RECLAW_MAC_SUFFIX: e.g. "-legacy" -> reclaw-macos-legacy-<arch>.zip (SDL2 is
#   inside the program then, RECLAW_BUNDLED_SDL: no Homebrew libraries)
set -e
REPO="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$1"; OUT="$2"
[ -x "$BUILD/openclaw" ] || { echo "usage: $0 <build dir> <out dir>"; exit 1; }
ARCH="$(uname -m)"
MACOS_MIN="${MACOSX_DEPLOYMENT_TARGET:-14.0}"
NAME="reclaw-macos${RECLAW_MAC_SUFFIX:-}-$ARCH"
APP="$OUT/ReClaw.app"
rm -rf "$APP"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"

"$REPO/scripts/stage_bundle.sh" "$APP/Contents/Resources"
ENGINE="$APP/Contents/MacOS/reclaw"
if [ -x "$BUILD/ReClaw-Start" ]; then
    ENGINE="$APP/Contents/MacOS/openclaw"
    cp "$BUILD/ReClaw-Start" "$APP/Contents/MacOS/reclaw"
    git -C "$REPO" show -s --format=%ct HEAD > "$APP/Contents/Resources/reclaw-build-epoch.txt"
fi
cp "$BUILD/openclaw" "$ENGINE"
strip -x "$ENGINE" || true

if otool -L "$ENGINE" | tail -n +2 | grep -qE "^[[:space:]]*(/opt/|/usr/local/)"; then
# Homebrew's SDL2 libraries into the app, with paths relative to it
dylibbundler -of -cd -b -x "$ENGINE" \
    -d "$APP/Contents/Frameworks/" -p "@executable_path/../Frameworks/"
# Homebrew's SDL2 is sdl2-compat: it loads SDL3 with dlopen() at run time,
# which dylibbundler cannot see. It looks next to itself (@loader_path) first.
SDL3=""
if [ ! -x /opt/local/bin/port ] && command -v brew >/dev/null && [ -d "$(brew --prefix sdl3 2>/dev/null)/lib" ]; then
    SDL3="$(brew --prefix sdl3)/lib/libSDL3.0.dylib"
fi
if [ -n "$SDL3" ] && [ -f "$SDL3" ]; then
    # Both names: sdl2-compat asks for libSDL3.dylib now, earlier versions for
    # libSDL3.0.dylib. With only the old name the app stopped at "Failed
    # loading SDL3 library" on every Mac without Homebrew's SDL3.
    cp -L "$SDL3" "$APP/Contents/Frameworks/libSDL3.dylib"
    chmod u+w "$APP/Contents/Frameworks/libSDL3.dylib"
    install_name_tool -id "@loader_path/libSDL3.dylib" "$APP/Contents/Frameworks/libSDL3.dylib"
    cp -L "$APP/Contents/Frameworks/libSDL3.dylib" "$APP/Contents/Frameworks/libSDL3.0.dylib"
    # SDL3's own non-system dependencies (normally none)
    otool -L "$APP/Contents/Frameworks/libSDL3.dylib" | tail -n +2 | awk '{print $1}' | grep -E "^/opt/local|^/opt/homebrew|^/usr/local" || true
fi
fi

# Icon (macOS makes the .icns from a set of PNG sizes)
ICONSET="$OUT/ReClaw.iconset"
rm -rf "$ICONSET"; mkdir -p "$ICONSET"
for s in 16 32 128 256 512; do
    sips -z $s $s "$REPO/platform/icon/reclaw-icon.png" --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
    d=$((s * 2))
    sips -z $d $d "$REPO/platform/icon/reclaw-icon.png" --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/ReClaw.icns"
rm -rf "$ICONSET"

VERSION="$(awk '/^#define RECLAW_VERSION / {gsub(/"/,"",$3); print $3}' "$REPO/OpenClaw/Engine/GameApp/ReclawVersion.h")"
: "${VERSION:?Missing ReClaw version}"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleName</key><string>ReClaw</string>
    <key>CFBundleDisplayName</key><string>ReClaw</string>
    <key>CFBundleIdentifier</key><string>io.github.eherbaciarz.reclaw</string>
    <key>CFBundleVersion</key><string>${VERSION}</string>
    <key>CFBundleShortVersionString</key><string>${VERSION}</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleExecutable</key><string>reclaw</string>
    <key>CFBundleIconFile</key><string>ReClaw</string>
    <key>LSMinimumSystemVersion</key><string>${MACOS_MIN}</string>
    <key>LSApplicationCategoryType</key><string>public.app-category.arcade-games</string>
    <key>NSHighResolutionCapable</key><true/>
    <key>GCSupportsControllerUserInteraction</key><true/>
</dict>
</plist>
PLIST

# No Apple developer certificate: an ad-hoc signature (Apple Silicon does not
# run unsigned code at all). The first start needs right click > Open.
# Nothing may still point into Homebrew (the player's Mac has no Homebrew)
LEFT=$(for f in "$ENGINE" "$APP/Contents/Frameworks/"*.dylib; do [ -f "$f" ] || continue; otool -L "$f" | tail -n +2 | awk '{print $1}'; done | grep -E "^/opt/local|^/opt/homebrew|^/usr/local" | sort -u || true)
if [ -n "$LEFT" ]; then echo "still linked to external libraries:"; echo "$LEFT"; exit 1; fi
ls "$APP/Contents/Frameworks"
codesign --force --deep --sign - "$APP"

sed "1s/macOS 14+/macOS ${MACOS_MIN%.0}+/" "$REPO/platform/macos/README.txt" > "$OUT/README.txt"
"$REPO/scripts/make_reclaw_tree.sh" "$OUT" portable
(cd "$OUT" && ditto -c -k --keepParent ReClaw.app "$NAME.zip" && zip -q "$NAME.zip" README.txt save/README.txt movies/README.txt data/"README - COPY REZ HERE.txt")
echo "$OUT/$NAME.zip"
