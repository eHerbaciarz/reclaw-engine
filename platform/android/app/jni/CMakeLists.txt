# Android: the game as libmain.so, loaded by SDL's Java activity
# (org.openclaw.claw.ClawActivity). SDL2 and its add-ons are built from
# source as shared libraries (platform/android/fetch-deps.sh fetches them).

cmake_minimum_required(VERSION 3.16)
project(ClawAndroid C CXX)

include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/BundledSDL.cmake")

# Gradle configures a separate CMake build for each ABI.
set(RECLAW_FFMPEG "${CMAKE_CURRENT_LIST_DIR}/../../build/ffmpeg/${ANDROID_ABI}")
if (NOT EXISTS "${RECLAW_FFMPEG}/lib/libavcodec.a")
    message(FATAL_ERROR "Missing movie codecs for ${ANDROID_ABI}. Run platform/android/build-movies.sh first.")
endif()
openclaw_add_game(main LIBRARY)
openclaw_bundled_sdl(main SHARED)
target_link_libraries(main PRIVATE z)
if (ANDROID)
    # FFmpeg's AArch64 assembly addresses internal tables directly. Keep
    # static codec symbols local to libmain.so while exporting SDL's entry point.
    target_link_options(main PRIVATE
        "-Wl,--exclude-libs,libavformat.a:libavcodec.a:libavutil.a")
    target_link_libraries(main PRIVATE log android)
endif()
