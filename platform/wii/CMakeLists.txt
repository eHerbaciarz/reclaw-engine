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
# CLAW.REZ from your copy of the game to data/ in it. The same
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
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/ConsoleUpdates.cmake")
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/updater_timebase.c")
set(WII_PORTLIBS "$ENV{DEVKITPRO}/portlibs/wii")
if(NOT EXISTS "${WII_PORTLIBS}/include/curl/curl.h")
    message(FATAL_ERROR "Run platform/wii/fetch-updater-deps.sh first")
endif()
target_include_directories(openclaw PRIVATE "${WII_PORTLIBS}/include" "$ENV{DEVKITPRO}/libogc/include")
target_link_directories(openclaw PRIVATE "${WII_PORTLIBS}/lib" "$ENV{DEVKITPRO}/libogc/lib/wii")
# New libogc provides the standard inet helpers itself. Remove only those
# duplicate members from a private archive copy, preserving the BSD socket shim.
set(WII_SOCKET "${CMAKE_BINARY_DIR}/libwiisocket-reclaw.a")
configure_file("$ENV{DEVKITPRO}/libogc/lib/wii/libwiisocket.a" "${WII_SOCKET}" COPYONLY)
execute_process(COMMAND "${CMAKE_NM}" -g --defined-only "$ENV{DEVKITPRO}/libogc/lib/wii/libogc.a"
    OUTPUT_VARIABLE OGC_SYMBOLS RESULT_VARIABLE NM_STATUS)
if(NOT NM_STATUS EQUAL 0)
    message(FATAL_ERROR "Unable to inspect libogc socket symbols")
endif()
foreach(helper inet_ntop inet_pton)
    if(OGC_SYMBOLS MATCHES "[Tt] ${helper}[\r\n]")
        execute_process(COMMAND "${CMAKE_AR}" d "${WII_SOCKET}" "${helper}.o" RESULT_VARIABLE AR_STATUS)
        if(NOT AR_STATUS EQUAL 0)
            message(FATAL_ERROR "Unable to remove duplicate ${helper}")
        endif()
    endif()
endforeach()
# Preserve BSD-socket symbol precedence over libogc.
target_link_libraries(openclaw PRIVATE curl ZLIB::ZLIB mbedtls mbedx509 mbedcrypto "${WII_SOCKET}" ogc "${WII_SOCKET}" m)
target_compile_options(openclaw PRIVATE -O2 -ffunction-sections -fdata-sections)
target_link_options(openclaw PRIVATE "-Wl,--gc-sections")
set_target_properties(openclaw PROPERTIES OUTPUT_NAME "boot" SUFFIX ".elf")
ogc_create_dol(openclaw)

openclaw_stage_bundle(openclaw_bundle "${CMAKE_BINARY_DIR}/reclaw" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
