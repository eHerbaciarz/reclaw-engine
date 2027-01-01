# ReClaw - PlayStation Portable build (pspdev) -> EBOOT.PBP
#
#   export PSPDEV=/usr/local/pspdev PATH=$PATH:$PSPDEV/bin
#   platform/deps/fetch.sh
#   cmake -S platform/psp -B build-psp -DCMAKE_TOOLCHAIN_FILE=$PSPDEV/psp/share/pspdev.cmake
#   cmake --build build-psp -j
#
# Needs: pspdev (release from github.com/pspdev/pspdev) and platform/deps/fetch.sh
# (SDL2 2.32 with its PSP backend and ReClaw's SDL-psp-textures.patch, compiled
# with the game). CI: .github/workflows/ports.yml (psp).
#
# EXPERIMENTAL. PSP-2000 / 3000 / Go / Street (64 MB of RAM), or a PS Vita with
# Adrenaline; the PSP-1000's 32 MB are most likely not enough.
# Install: the folder reclaw/ to ms0:/PSP/GAME/RECLAW/; CLAW.REZ from your copy
# of the game to data/ in it.

cmake_minimum_required(VERSION 3.16)
project(ReClawPSP C CXX)

# As on the PS2: tile physics only (docs/FIZYKA_KAFELKI.md)
if (NOT DEFINED RECLAW_NO_BOX2D)
    set(RECLAW_NO_BOX2D ON)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

openclaw_add_game(openclaw)
option(RECLAW_PSP_LUA "Enable CrazyHook logic for custom levels" ON)
if(RECLAW_PSP_LUA)
    openclaw_add_lua(openclaw)
endif()
openclaw_bundled_sdl(openclaw)
target_compile_definitions(openclaw PRIVATE RECLAW_PSP=1 RECLAW_LOWMEM=1 OPENCLAW_STARTUP_TRACE=1 RECLAW_TEXTURE_16BIT=1)
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/psp_app.c")
find_package(ZLIB REQUIRED)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/ConsoleUpdates.cmake")
if(RECLAW_STARTUP_UPDATES)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(UPDATECURL REQUIRED libcurl)
    target_include_directories(openclaw PRIVATE ${UPDATECURL_INCLUDE_DIRS})
    target_link_directories(openclaw PRIVATE ${UPDATECURL_STATIC_LIBRARY_DIRS})
    target_link_libraries(openclaw PRIVATE ${UPDATECURL_STATIC_LIBRARIES} mbedcrypto ZLIB::ZLIB m psppower pspnet pspnet_inet pspnet_apctl psputility pspwlan)
else()
    target_link_libraries(openclaw PRIVATE ZLIB::ZLIB m psppower)
endif()

# The Allegrex has only a single precision FPU: 1.0f, not 1.0 where C++ lets the
# compiler choose, is worth more here than on any other port. -O2 with unused
# code left out.
target_compile_options(openclaw PRIVATE -O2 -ffunction-sections -fdata-sections)
target_link_options(openclaw PRIVATE "-Wl,--gc-sections")
set_target_properties(openclaw PROPERTIES OUTPUT_NAME "reclaw" SUFFIX ".elf")

create_pbp_file(TARGET openclaw
    TITLE "ReClaw"
    ICON_PATH "${CMAKE_CURRENT_LIST_DIR}/ICON0.PNG"
    BACKGROUND_PATH "${CMAKE_CURRENT_LIST_DIR}/PIC1.PNG"
    MEMSIZE 1
    BUILD_PRX)

openclaw_stage_bundle(openclaw_bundle "${CMAKE_BINARY_DIR}/reclaw" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
