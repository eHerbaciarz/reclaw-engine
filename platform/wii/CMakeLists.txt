# ReClaw - Nintendo Wii build (devkitPPC + libogc) -> boot.dol
#
#   cmake -S platform/wii -B build-wii -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/Wii.cmake
#   cmake --build build-wii -j
#
# Needs: (dkp-)pacman -S wii-dev ppc-zlib, and platform/deps/fetch.sh wii
# (devkitPro's Wii SDL2 with its GX renderer and ReClaw's SDLogc-textures.patch,
# compiled with the game). CI: .github/workflows/ports.yml (wii).
#
# EXPERIMENTAL. 24 + 64 MB of RAM: the small consoles' memory paths (LOWMEM).
# Install (Homebrew Channel): the folder reclaw/ to sd:/apps/ (or usb:/apps/);
# CLAW.REZ from your copy of the game to data/pl/ or data/en/ in it. The same
# boot.dol runs in Dolphin (with an SD card image or folder).

cmake_minimum_required(VERSION 3.16)
project(ReClawWii C CXX)

# As on the PS2: tile physics only (docs/FIZYKA_KAFELKI.md)
if (NOT DEFINED RECLAW_NO_BOX2D)
    set(RECLAW_NO_BOX2D ON)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

set(SDL_OPENGL OFF CACHE BOOL "" FORCE)   # (the GX renderer; no OpenGX)
openclaw_add_game(openclaw)
openclaw_bundled_sdl(openclaw SDL_DIR "${OPENCLAW_DEPS}/SDL-ogc")
target_compile_definitions(openclaw PRIVATE RECLAW_WII=1 RECLAW_LOWMEM=1 OPENCLAW_STARTUP_TRACE=1 RECLAW_TEXTURE_16BIT=1)
find_package(ZLIB REQUIRED)
target_link_libraries(openclaw PRIVATE ZLIB::ZLIB m)
target_compile_options(openclaw PRIVATE -O2 -ffunction-sections -fdata-sections)
target_link_options(openclaw PRIVATE "-Wl,--gc-sections")
set_target_properties(openclaw PROPERTIES OUTPUT_NAME "boot" SUFFIX ".elf")
ogc_create_dol(openclaw)

openclaw_stage_bundle(openclaw_bundle "${CMAKE_BINARY_DIR}/reclaw" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
