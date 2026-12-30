# Android: the game as libmain.so, loaded by SDL's Java activity
# (org.openclaw.claw.ClawActivity). SDL2 and its add-ons are built from
# source as shared libraries (platform/android/fetch-deps.sh fetches them).

cmake_minimum_required(VERSION 3.16)
project(ClawAndroid C CXX)

# Each APK ABI needs its own NDK-built static decoder libraries.
if(DEFINED ENV{RECLAW_ANDROID_FFMPEG_ROOT})
    set(RECLAW_FFMPEG "$ENV{RECLAW_ANDROID_FFMPEG_ROOT}/${ANDROID_ABI}" CACHE PATH "Android FFmpeg prefix" FORCE)
    foreach(lib avcodec avformat avutil)
        if(NOT EXISTS "${RECLAW_FFMPEG}/lib/lib${lib}.a")
            message(FATAL_ERROR "Missing Android FFmpeg ${lib} for ${ANDROID_ABI}")
        endif()
    endforeach()
endif()
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/OpenClawGame.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../../../cmake/BundledSDL.cmake")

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
