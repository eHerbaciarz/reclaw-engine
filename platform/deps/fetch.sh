#!/bin/bash
# Fetches the sources of SDL2 and its add-on libraries that the Android, 3DS
# and Wii U builds compile together with the game (platform/cmake/BundledSDL.cmake).
#   platform/deps/fetch.sh          upstream SDL (Android, 3DS)
#   platform/deps/fetch.sh wiiu     + devkitPro's Wii U SDL (GX2 renderer,
#                                     TV / GamePad windows)
#   platform/deps/fetch.sh wii      + devkitPro's Wii SDL (GX renderer)
set -e
SRC="$(cd "$(dirname "$0")" && pwd)/src"
mkdir -p "$SRC"
clone() { # url tag dir
    [ -d "$SRC/$3" ] || git clone -q --depth 1 -b "$2" "$1" "$SRC/$3"
}
clone https://github.com/libsdl-org/SDL       release-2.32.10 SDL
clone https://github.com/libsdl-org/SDL_image release-2.8.12  SDL_image
clone https://github.com/libsdl-org/SDL_mixer release-2.8.2   SDL_mixer
clone https://github.com/libsdl-org/SDL_ttf   release-2.24.0  SDL_ttf
# SDL_ttf's own copy of FreeType (the only vendored library needed: images use
# stb_image, sounds are WAV)
if [ ! -f "$SRC/SDL_ttf/external/freetype/CMakeLists.txt" ]; then
    git -C "$SRC/SDL_ttf" submodule update --init --depth 1 external/freetype
fi
if [ "$1" = "wiiu" ]; then
    clone https://github.com/devkitPro/SDL wiiu-sdl2-2.28 SDL-wiiu
fi
if [ "$1" = "wii" ]; then
    # (the patch stops the build if the branch has moved on: remake it then)
    if [ ! -d "$SRC/SDL-ogc" ]; then
        clone https://github.com/devkitPro/SDL ogc-sdl-2.28 SDL-ogc
        git -C "$SRC/SDL-ogc" apply "$(dirname "$SRC")/patches/SDLogc-textures.patch"
    fi
fi
# ReClaw fixes on top of the upstream sources (applied once)
for p in "$(dirname "$SRC")"/patches/SDL-*.patch; do
    [ -f "$p" ] || continue
    if git -C "$SRC/SDL" apply --check "$p" 2>/dev/null; then
        git -C "$SRC/SDL" apply "$p"
    fi
done
echo "sources ready in $SRC"
