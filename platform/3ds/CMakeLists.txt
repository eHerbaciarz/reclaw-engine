# ReClaw - Nintendo 3DS build (devkitARM + libctru) -> reclaw.3dsx
#
#   cmake -S platform/3ds -B build-3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake
#   cmake --build build-3ds -j
#
# Needs: (dkp-)pacman -S 3ds-dev 3ds-zlib, and platform/deps/fetch.sh
# (SDL2 and its add-ons are compiled from source with the game).
# CI: .github/workflows/3ds.yml (devkitpro/devkitarm image)
#
# The game runs on the top screen (400x240); the bottom screen shows the main
# menu's map with the player's status (Engine/UserInterface/SecondScreen.cpp).
# Install: reclaw.3dsx to sdmc:/3ds/reclaw/ (or reclaw.cia with FBI); the first
# start creates sdmc:/3ds/reclaw/ with data/, ... - CLAW.REZ (+ CLAW.FEC)
# from your copy of the game goes to data/. New 3DS / 2DS XL is recommended;
# the old models use a reduced-memory profile (experimental).

cmake_minimum_required(VERSION 3.16)
project(ClawN3DS C CXX)

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

openclaw_add_game(openclaw)
openclaw_bundled_sdl(openclaw)          # SDL's main() (SDL2main) sets up the screens
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/heap.c")
target_link_options(openclaw PRIVATE "-Wl,--wrap=__system_allocateHeaps" "-Wl,-Map=${CMAKE_BINARY_DIR}/reclaw-3ds.map")
# Keep debug information in the ELF for future crash dumps; 3dsx packaging
# only includes the loadable segments, not the debug sections.
target_compile_options(openclaw PRIVATE -g)
add_custom_command(TARGET openclaw POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy "$<TARGET_FILE:openclaw>" "${CMAKE_BINARY_DIR}/reclaw-symbols.elf"
    VERBATIM)
find_package(ZLIB REQUIRED)
# Drawing on the GPU (citro3d): every SDL render call of the game goes
# through gpu/n3ds_gpu.cpp (force-included gpu/n3ds_gpu.h).
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/gpu/n3ds_gpu.cpp")
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/gpu/n3ds_gpu.cpp" PROPERTIES COMPILE_DEFINITIONS RECLAW_GPU_IMPL)
target_include_directories(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/gpu")
target_compile_options(openclaw PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_LIST_DIR}/gpu/n3ds_gpu.h>")
target_compile_definitions(openclaw PRIVATE RECLAW_3DS_GPU RECLAW_GPU)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/ConsoleUpdates.cmake")
target_link_libraries(openclaw PRIVATE curl mbedtls mbedx509 mbedcrypto ZLIB::ZLIB citro3d ctru m)
# Startup trace and fps every 5 s in reclaw.log (first 3DS builds).
target_compile_definitions(openclaw PRIVATE OPENCLAW_STARTUP_TRACE)

set(BUNDLE "${CMAKE_BINARY_DIR}/romfs")
openclaw_stage_bundle(openclaw_bundle "${BUNDLE}" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
dkp_add_asset_target(claw_romfs "${BUNDLE}")
set_property(TARGET claw_romfs APPEND PROPERTY DKP_ASSET_FILES ${OPENCLAW_BUNDLE_FILES})

ctr_generate_smdh(reclaw.smdh
    NAME        "ReClaw"
    DESCRIPTION "Engine for Claw (1997) - needs CLAW.REZ"
    AUTHOR      "OpenClaw, claw-web, Herbaciarz"
    ICON        "${CMAKE_CURRENT_LIST_DIR}/icon.png")

ctr_create_3dsx(openclaw
    OUTPUT "${CMAKE_BINARY_DIR}/reclaw.3dsx"
    SMDH   "${CMAKE_BINARY_DIR}/reclaw.smdh"
    ROMFS  claw_romfs)
