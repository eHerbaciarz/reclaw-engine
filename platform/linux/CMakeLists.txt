# Native desktop build (Linux) of the merged engine.
#
# The repository's root CMakeLists.txt is the Emscripten/WebAssembly build and is
# left untouched. This one builds the same game code natively against system
# SDL2 — it is also the quickest way to test changes meant for the Nintendo
# Switch port (platform/switch), which uses the identical source selection.
#
#   cmake -S platform/linux -B build-linux -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-linux -j
#   cd Build_Release && ../build-linux/openclaw
#
# Requires: SDL2, SDL2_image, SDL2_mixer, SDL2_ttf, SDL2_gfx, zlib (pkg-config).

cmake_minimum_required(VERSION 3.16)
project(OpenClawNative CXX C)

include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")

find_package(Threads REQUIRED)

# SDL2 and its add-ons compiled from source into the program instead of the
# system's libraries (sources: platform/deps/fetch.sh). For the macOS package
# for older systems: Homebrew's libraries need a recent macOS.
option(RECLAW_BUNDLED_SDL "Build SDL2, SDL2_image, SDL2_mixer and SDL2_ttf from source" OFF)
if (NOT RECLAW_BUNDLED_SDL)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2LIBS REQUIRED IMPORTED_TARGET sdl2 SDL2_image SDL2_mixer SDL2_ttf zlib)
# SDL2_gfx (only the physics debug view uses it) is optional: its pkg-config
# name differs between distributions and Homebrew.
pkg_search_module(SDL2GFX QUIET IMPORTED_TARGET SDL2_gfx sdl2_gfx SDL2_gfx-1.0)
endif()

openclaw_add_game(openclaw)
openclaw_add_lua(openclaw)
if (RECLAW_BUNDLED_SDL)
    include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")
    if (APPLE)
        # PNG through stb_image as on the consoles, not Apple's ImageIO
        set(SDL2IMAGE_BACKEND_IMAGEIO OFF CACHE BOOL "" FORCE)
    endif()
    openclaw_bundled_sdl(openclaw)
    find_package(ZLIB REQUIRED)
    target_link_libraries(openclaw PRIVATE ZLIB::ZLIB Threads::Threads)
else()
    target_link_libraries(openclaw PRIVATE PkgConfig::SDL2LIBS Threads::Threads)
endif()
# Tester only: scripts/routes/find_route.py plays the running game in branches (fork)
option(RECLAW_ROUTE_SEARCH "Route search server for scripts/routes" OFF)
if (RECLAW_ROUTE_SEARCH)
    target_compile_definitions(openclaw PRIVATE RECLAW_ROUTE_SEARCH=1)
endif()
# The engine includes <SDL2/SDL.h>: the parents of pkg-config's .../include/SDL2
# (on macOS /opt/homebrew/include is not searched by default, and the old
# SDL 2.0.4 headers in ThirdParty/ would be picked up instead).
message(STATUS "SDL2 include dirs: ${SDL2LIBS_INCLUDE_DIRS}")
foreach(_dir ${SDL2LIBS_INCLUDE_DIRS})
    if (_dir MATCHES "/SDL2$")
        get_filename_component(_parent "${_dir}" DIRECTORY)
        target_include_directories(openclaw BEFORE PRIVATE "${_parent}")
    endif()
endforeach()
if (RECLAW_BUNDLED_SDL)
    # (BundledSDL.cmake: no SDL2_gfx)
elseif (SDL2GFX_FOUND)
    target_link_libraries(openclaw PRIVATE PkgConfig::SDL2GFX)
else()
    message(STATUS "SDL2_gfx not found: building without the physics debug view")
    target_compile_definitions(openclaw PRIVATE OPENCLAW_NO_SDL2_GFX=1)
endif()

# Windows (MinGW-w64 cross build, see platform/windows/build.sh): sockets for
# the network race, no runtime DLLs of the compiler.
option(RECLAW_ROUTE_RNG "Match Linux autoplay rand() on MinGW test builds" OFF)
if (RECLAW_ROUTE_RNG)
    if (NOT MINGW)
        message(FATAL_ERROR "RECLAW_ROUTE_RNG requires the MinGW linker")
    endif()
    target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../windows/RouteRandom.cpp")
    target_link_options(openclaw PRIVATE -Wl,--wrap=rand,--wrap=srand)
endif()

if (WIN32)
    target_link_libraries(openclaw PRIVATE ws2_32 iphlpapi)
    # SDL2_image is a static library here: its PNG support needs libpng/zlib
    # after it on the link line.
    set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_CXX_STANDARD_LIBRARIES} -L${MINGW_PREFIX}/lib -lpng16 -lz")
    target_link_options(openclaw PRIVATE -static-libgcc -static-libstdc++ -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic)
    # ReClaw.exe with the ReClaw icon and version info (Task Manager, Explorer)
    enable_language(RC)
    target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../windows/reclaw.rc")
    set_target_properties(openclaw PROPERTIES OUTPUT_NAME "ReClaw")
endif()
