# ReClaw - Sega Dreamcast build (KallistiOS + GPF's SDL2 Dreamcast port)
#   -> reclaw.elf, 1ST_READ.BIN
#
#   source /opt/toolchains/dc/kos/environ.sh
#   cmake -S platform/dreamcast -B build-dc \
#         -DCMAKE_TOOLCHAIN_FILE=$KOS_BASE/utils/cmake/kallistios.toolchain.cmake \
#         -DRECLAW_DC_SDL=<GPF/SDL2 dreamcastSDL2 checkout, with
#                          platform/deps/patches/SDLdc-textures.patch applied>
#   cmake --build build-dc -j
#
# EXPERIMENTAL: the Dreamcast has 16 MB of RAM; the engine was written for far
# more and is not expected to get far. The disc holds the game files (/cd/),
# saves go to the RAM disk (/ram/, no folders there), the log to the serial port. CI: .github/workflows/ports.yml

cmake_minimum_required(VERSION 3.16)
project(ReClawDreamcast C CXX)

set(RECLAW_DC_SDL "" CACHE PATH "GPF/SDL2 (branch dreamcastSDL2) source tree")
if (NOT EXISTS "${RECLAW_DC_SDL}/CMakeLists.txt")
    message(FATAL_ERROR "RECLAW_DC_SDL must point to a checkout of https://github.com/GPF/SDL2 (dreamcastSDL2)")
endif()

# No Box2D on the Dreamcast, as on PS2, PSP and Wii: the tile physics (tiles5)
# only, about 5 times less memory (PC) for a level's physics (docs/FIZYKA_KAFELKI.md).
# -DRECLAW_NO_BOX2D=OFF builds it with Box2D.
if (NOT DEFINED RECLAW_NO_BOX2D)
    set(RECLAW_NO_BOX2D ON)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

# Upstream SDL_image / SDL_mixer / SDL_ttf over the Dreamcast SDL2
set(SDL_OPENGL OFF CACHE BOOL "" FORCE)
# SDL's native PVR renderer (GPF): the pictures drawn by the Dreamcast's GPU
# from its video memory. Needs current KallistiOS (CI rebuilds it).
set(SDL_VIDEO_RENDER_DREAMCAST_PVR ON CACHE BOOL "" FORCE)
# Memory (16 MB, the program included): small code, unused parts left out -
# 4 MB instead of 6. What runs all the time in a level is made for speed below.
# No locks around function-local statics (a mutex at every use).
foreach(lang C CXX)
    set(CMAKE_${lang}_FLAGS_RELEASE "-Os -DNDEBUG -ffunction-sections -fdata-sections")
endforeach()
string(APPEND CMAKE_CXX_FLAGS_RELEASE " -fno-threadsafe-statics")
string(APPEND CMAKE_EXE_LINKER_FLAGS " -Wl,--gc-sections")
openclaw_add_game(openclaw)
file(GLOB reclaw_fast_sources
    "${OPENCLAW_REPO}/OpenClaw/Engine/Physics/*.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Physics/NoBox2D/*.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Scene/*.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Actor/Actor*.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Actor/Components/Animation*.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Actor/Components/RenderComponent.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Actor/Components/PositionComponent.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Actor/Components/PhysicsComponent.cpp"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Graphics2D/Image.cpp"
    "${OPENCLAW_REPO}/libwap/PidFile.cpp"
    "${OPENCLAW_REPO}/Box2D/Box2D/Collision/*.cpp")
set_source_files_properties(${reclaw_fast_sources} PROPERTIES COMPILE_OPTIONS "-O2")
# Pictures: PNG, PCX, TGA and BMP only
foreach(opt GIF JPG LBM PNM QOI SVG XCF XPM XV)
    set(SDL2IMAGE_${opt} OFF CACHE BOOL "" FORCE)
endforeach()
openclaw_bundled_sdl(openclaw SDL_DIR "${RECLAW_DC_SDL}")
# What this port never uses stays out of the program - the levels need the memory:
# SDL's software renderer and its scaling / tinting copies made for speed (the plain
# ones do the same), FreeType's readers of other fonts than TrueType.
target_compile_definitions(SDL2-static PRIVATE SDL_VIDEO_RENDER_SW=0 SDL_HAVE_BLIT_AUTO=0 SDL_HAVE_RLE=0)
target_compile_definitions(freetype PRIVATE "FT_CONFIG_MODULES_H=\"${CMAKE_CURRENT_LIST_DIR}/dc_ftmodule.h\"")
file(GLOB reclaw_fast_sdl "${RECLAW_DC_SDL}/src/render/*.c" "${RECLAW_DC_SDL}/src/render/dreamcast/*.c" "${RECLAW_DC_SDL}/src/audio/SDL_mix.c")
set_source_files_properties(${reclaw_fast_sdl} TARGET_DIRECTORY SDL2-static PROPERTIES COMPILE_OPTIONS "-O2")
target_compile_definitions(openclaw PRIVATE RECLAW_DREAMCAST=1 RECLAW_LOWMEM=1 OPENCLAW_STARTUP_TRACE=1 RECLAW_TEXTURE_16BIT=1)
# Positions in float: a third of the size of the actors' numbers (Util/Point.h)
target_compile_definitions(openclaw PRIVATE RECLAW_POINT_FLOAT=1)
# shared_ptr counts through the atomic functions, not with a mutex of 12 bytes
# in every one of them (the SH4 compiler picks that by itself)
target_compile_definitions(openclaw PRIVATE _GLIBCXX_HAVE_ATOMIC_LOCK_POLICY=1)
target_compile_options(openclaw PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_LIST_DIR}/dc_cxx_compat.h>")

find_package(ZLIB QUIET)
if (ZLIB_FOUND)
    target_link_libraries(openclaw PRIVATE ZLIB::ZLIB)
else()
    target_link_libraries(openclaw PRIVATE z)
endif()
# SDL's Dreamcast video driver always contains its GLdc glue (kos-ports libGL)
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/dc_sdl_compat.c"
    "${CMAKE_CURRENT_LIST_DIR}/dc_abort.c"
    "${CMAKE_CURRENT_LIST_DIR}/dc_atomics.cpp")
set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/dc_atomics.cpp" PROPERTIES COMPILE_OPTIONS "-O2")
target_link_libraries(openclaw PRIVATE GL m)
set_target_properties(openclaw PROPERTIES OUTPUT_NAME "reclaw" SUFFIX ".elf")

# Files that go on the disc next to 1ST_READ.BIN (no game data)
openclaw_stage_bundle(openclaw_bundle "${CMAKE_BINARY_DIR}/disc" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
