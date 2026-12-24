# ReClaw - PlayStation 2 build (ps2dev: ps2toolchain + ps2sdk + gsKit) -> reclaw.elf
#
#   cmake -S platform/ps2 -B build-ps2 -DCMAKE_TOOLCHAIN_FILE=$PS2SDK/ps2dev.cmake
#   cmake --build build-ps2 -j
#
# Needs: the ps2dev/ps2dev image (or ps2dev installed locally) and
# platform/deps/fetch.sh (SDL2 2.32 with its PS2 backend and the add-ons are
# compiled from source with the game). CI: .github/workflows/ports.yml (ps2).
#
# EXPERIMENTAL: the PS2 has 32 MB of RAM; the engine was written for far more.
# Install: reclaw.elf and the bundled files to mass:/reclaw/ (USB) and start it
# with wLaunchELF; CLAW.REZ (+ CLAW.FEC) from your copy of the game goes to
# data/pl/ or data/en/. Emulator: PCSX2 (host: folder or the USB image).

cmake_minimum_required(VERSION 3.16)
project(ReClawPS2 C CXX)

# No Box2D on PS2: the tile physics without Box2D's solver (tiles5) only -
# Box2D's contacts, solver, broad-phase tree and joints are not built
# (docs/FIZYKA_KAFELKI.md). -DRECLAW_NO_BOX2D=OFF builds it with Box2D.
if (NOT DEFINED RECLAW_NO_BOX2D)
    set(RECLAW_NO_BOX2D ON)
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/BundledSDL.cmake")

openclaw_add_game(openclaw)
openclaw_bundled_sdl(openclaw)
target_compile_definitions(openclaw PRIVATE RECLAW_PS2=1 RECLAW_LOWMEM=1 OPENCLAW_STARTUP_TRACE=1 RECLAW_TEXTURE_16BIT=1)
# Positions in float: the EE's FPU has no double, each operation is a library call
target_compile_definitions(openclaw PRIVATE RECLAW_POINT_FLOAT=1)

find_package(ZLIB QUIET)
if (ZLIB_FOUND)
    target_link_libraries(openclaw PRIVATE ZLIB::ZLIB)
else()
    target_include_directories(openclaw PRIVATE "$ENV{PS2SDK}/ports/include")
    target_link_libraries(openclaw PRIVATE "$ENV{PS2SDK}/ports/lib/libz.a")
endif()
target_link_libraries(openclaw PRIVATE m)
# std::shared_ptr without a kernel semaphore per object (ps2_atomic.c): the
# kernel has only a few hundred and the game ran out of them in the menu
target_compile_options(openclaw PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-D_GLIBCXX_HAVE_ATOMIC_LOCK_POLICY>)
target_sources(openclaw PRIVATE "${CMAKE_CURRENT_LIST_DIR}/ps2_atomic.c" "${CMAKE_CURRENT_LIST_DIR}/ps2_lock_policy_check.cpp" "${CMAKE_CURRENT_LIST_DIR}/ps2_new.cpp" "${CMAKE_CURRENT_LIST_DIR}/ps2_crash.c")
# CPU errors to reclaw.log (ps2_crash.c): ps2sdk's level 1 exception hooks
target_link_libraries(openclaw PRIVATE eedebug)
set_target_properties(openclaw PROPERTIES OUTPUT_NAME "reclaw" SUFFIX ".elf")
# Main stack: 256 KB (ps2sdk's default is 128 KB; the deepest step seen, the
# menu, used a few KB). Every KB here is taken from the heap.
target_link_options(openclaw PRIVATE "-Wl,--defsym,_stack_size=0x40000")
# Smaller program = more heap (32 MB in all): optimised for size, unused code
# and data left out by the linker
target_compile_options(openclaw PRIVATE -Os -ffunction-sections -fdata-sections)
target_link_options(openclaw PRIVATE "-Wl,--gc-sections")
# Failed allocations in C code logged (ps2_new.cpp)
target_link_options(openclaw PRIVATE "-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=memalign")

# What runs all the time in a level: made for speed (the same files as on the Dreamcast)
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

openclaw_stage_bundle(openclaw_bundle "${CMAKE_BINARY_DIR}/reclaw" "${CMAKE_CURRENT_LIST_DIR}/config.xml")
# The movie decoder and the picture copy run every frame of a movie: -O2 for
# those two files (the rest stays -Os for memory)
set_source_files_properties(
    "${OPENCLAW_REPO}/ThirdParty/libsmacker/smacker.c"
    "${OPENCLAW_REPO}/OpenClaw/Engine/Video/Native/MoviePlayer.cpp"
    PROPERTIES COMPILE_OPTIONS "-O2")
