# Shared part of every native build (desktop and consoles): which sources make
# up the game, include paths and compiler flags. Each platform's CMakeLists.txt
# includes this file, calls openclaw_add_game() and then adds its own
# libraries and packaging.
#
# Keep the source selection in sync with platform/switch/Makefile.

get_filename_component(OPENCLAW_REPO "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
if (NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# RECLAW_NO_BOX2D (set ON by a platform before including this file): the game
# without Box2D - tile physics "tiles5" only; Box2D's bodies, fixtures and
# world come from OpenClaw/Engine/Physics/NoBox2D, and only Box2D's Common/
# and shapes (Collision/Shapes, b2Collision, b2Distance) are built.
if (NOT DEFINED RECLAW_NO_BOX2D)
    set(RECLAW_NO_BOX2D OFF)
endif()

function(openclaw_sources out_var)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS
        "${OPENCLAW_REPO}/OpenClaw/*.cpp"
        "${OPENCLAW_REPO}/libwap/*.cpp"
        "${OPENCLAW_REPO}/Box2D/Box2D/*.cpp"
        "${OPENCLAW_REPO}/ThirdParty/Tinyxml/*.cpp")
    list(FILTER sources EXCLUDE REGEX "/WASM/")                                  # browser-only backends
    list(FILTER sources EXCLUDE REGEX "/OpenClaw/Engine/Graphics/[^/]+\\.cpp$")  # WebGL graphics layer
    list(FILTER sources EXCLUDE REGEX "/OpenClaw/Engine/Graphics/(Generic|WebGL|WebGPU)/")
    list(FILTER sources EXCLUDE REGEX "/Audio/WebAudioAPI\\.cpp$")
    list(FILTER sources EXCLUDE REGEX "/libwap/Miniz\\.cpp$")                    # same miniz as Engine/Resource
    list(FILTER sources EXCLUDE REGEX "/Tinyxml/xmltest\\.cpp$")
    if (RECLAW_NO_BOX2D)
        list(FILTER sources EXCLUDE REGEX "/Box2D/Box2D/(Dynamics|Rope)/")
        list(FILTER sources EXCLUDE REGEX "/Box2D/Box2D/Collision/b2(BroadPhase|DynamicTree|TimeOfImpact|CollideCircle|CollideEdge|CollidePolygon)\\.cpp$")
    endif()
    # libsmacker (LGPL-2.1, C): decoder for the original Smacker cutscenes
    list(APPEND sources "${OPENCLAW_REPO}/ThirdParty/libsmacker/smacker.c")
    set(${out_var} ${sources} PARENT_SCOPE)
endfunction()

# openclaw_add_game(<target> [LIBRARY])
#   LIBRARY: build a shared library instead of an executable (Android).
function(openclaw_add_game target)
    cmake_parse_arguments(ARG "LIBRARY" "" "" ${ARGN})
    openclaw_sources(sources)
    if (ARG_LIBRARY)
        add_library(${target} SHARED ${sources})
    else()
        add_executable(${target} ${sources})
    endif()

    if (RECLAW_NO_BOX2D)
        # (its Box2D/Box2D.h is found before Box2D's own)
        target_include_directories(${target} PRIVATE "${OPENCLAW_REPO}/OpenClaw/Engine/Physics/NoBox2D")
        target_compile_definitions(${target} PRIVATE RECLAW_NO_BOX2D=1)
        message(STATUS "Physics: without Box2D (tile physics tiles5 only)")
    endif()
    target_include_directories(${target} PRIVATE
        "${OPENCLAW_REPO}/OpenClaw"
        "${OPENCLAW_REPO}/Box2D"
        "${OPENCLAW_REPO}/libwap"
        "${OPENCLAW_REPO}/ThirdParty/Tinyxml")
    # ThirdParty/ also bundles SDL 2.0.4 headers for the old Windows build;
    # searched last so <SDL2/...> matches the SDL that is linked.
    target_compile_options(${target} PRIVATE "-idirafter" "${OPENCLAW_REPO}/ThirdParty")
    target_compile_definitions(${target} PRIVATE OPENCLAW_NATIVE=1)
    target_compile_options(${target} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-fpermissive>
        -Wno-narrowing -w)
    openclaw_link_ffmpeg(${target})
endfunction()

# openclaw_add_lua(<target>): scripts of custom levels (OpenClaw/Engine/Lua/LuaLevel.h),
# Lua 5.1 from ThirdParty/lua51. Desktop only for now; needs std::filesystem.
function(openclaw_add_lua target)
    file(GLOB lua_sources CONFIGURE_DEPENDS "${OPENCLAW_REPO}/ThirdParty/lua51/*.c")
    target_sources(${target} PRIVATE ${lua_sources})
    target_compile_definitions(${target} PRIVATE RECLAW_LUA=1)
endfunction()

# Remastered movies: movies/movie_XX.mpg (MPEG-1, pl_mpeg) always; movie_XX.mp4
# (H.264 + AAC) and movie_XX.avi (Xvid + MP3) when RECLAW_FFMPEG points to a static FFmpeg made by
# scripts/build_ffmpeg_min.sh (or the environment variable RECLAW_FFMPEG).
set(RECLAW_FFMPEG "$ENV{RECLAW_FFMPEG}" CACHE PATH "prefix of a minimal static FFmpeg (optional)")
function(openclaw_link_ffmpeg target)
    if (RECLAW_FFMPEG AND EXISTS "${RECLAW_FFMPEG}/lib/libavcodec.a")
        target_compile_definitions(${target} PRIVATE OPENCLAW_HAVE_FFMPEG=1)
        target_include_directories(${target} PRIVATE "${RECLAW_FFMPEG}/include")
        target_link_libraries(${target} PRIVATE
            "${RECLAW_FFMPEG}/lib/libavformat.a" "${RECLAW_FFMPEG}/lib/libavcodec.a" "${RECLAW_FFMPEG}/lib/libavutil.a")
        if (WIN32)
            target_link_libraries(${target} PRIVATE bcrypt)   # (libavutil's random seed)
        endif()
        target_link_libraries(${target} PRIVATE m)
        message(STATUS "Remastered movies: .mp4 / .avi (FFmpeg in ${RECLAW_FFMPEG}) and .mpg")
    else()
        message(STATUS "Remastered movies: .mpg only (no RECLAW_FFMPEG)")
    endif()
endfunction()

# openclaw_link_sdl(<target> [NO_GFX])
#   Links SDL2 and its add-on libraries through pkg-config, statically
#   (consoles have no shared libraries). NO_GFX: the platform has no
#   SDL2_gfx (only the physics debug view used it).
function(openclaw_link_sdl target)
    cmake_parse_arguments(ARG "NO_GFX" "" "" ${ARGN})
    find_package(PkgConfig REQUIRED)
    set(modules SDL2_mixer SDL2_image SDL2_ttf)
    if (NOT ARG_NO_GFX)
        list(APPEND modules SDL2_gfx)
    else()
        target_compile_definitions(${target} PRIVATE OPENCLAW_NO_SDL2_GFX=1)
    endif()
    list(APPEND modules sdl2 zlib)
    pkg_check_modules(OPENCLAW_SDL REQUIRED ${modules})
    target_include_directories(${target} PRIVATE ${OPENCLAW_SDL_STATIC_INCLUDE_DIRS})
    target_compile_options(${target} PRIVATE ${OPENCLAW_SDL_STATIC_CFLAGS_OTHER})
    set(ldflags ${OPENCLAW_SDL_STATIC_LDFLAGS})
    if (PS4)
        # The PS4 toolchain links with ld.lld directly: only -L / -l are valid.
        list(FILTER ldflags INCLUDE REGEX "^-[Ll]")
        list(FILTER ldflags EXCLUDE REGEX "^-lpthread$|^-lm$")
        # PacBrew's SDL2_mixer.pc no longer lists vorbisfile (music_ogg.c needs ov_*)
        list(APPEND ldflags -lvorbisfile -lvorbis -logg)
    endif()
    target_link_libraries(${target} PRIVATE ${ldflags})
endfunction()

# Copies the files that ship with the port (no game data) into <dir>:
#   config.xml ASSETS.ZIP clacon.ttf console02.tga splash.ttf subtitles.ttf menufont.ttf
#   music/soundfont.sf3
# as build outputs (packaging steps can depend on the files), plus the target
# <name> that builds them.
function(openclaw_stage_bundle name dir config)
    file(GLOB_RECURSE assets CONFIGURE_DEPENDS "${OPENCLAW_REPO}/Build_Release/ASSETS/*")
    set(outputs
        "${dir}/config.xml" "${dir}/ASSETS.ZIP" "${dir}/clacon.ttf" "${dir}/console02.tga"
        "${dir}/splash.ttf" "${dir}/subtitles.ttf" "${dir}/menufont.ttf" "${dir}/music/soundfont.sf3")
    # translations of the port's texts (pl/en are built in, xx is the template)
    file(GLOB lang_files CONFIGURE_DEPENDS "${OPENCLAW_REPO}/Build_Release/lang/*/menu/strings.txt")
    foreach(f ${lang_files})
        get_filename_component(code_dir "${f}" DIRECTORY)
        get_filename_component(code_dir "${code_dir}" DIRECTORY)
        get_filename_component(code "${code_dir}" NAME)
        if(NOT code MATCHES "^(pl|en|xx)$")
            list(APPEND outputs "${dir}/lang/${code}/menu/strings.txt")
            list(APPEND assets "${f}")
        endif()
    endforeach()
    add_custom_command(OUTPUT ${outputs}
        COMMAND bash "${OPENCLAW_REPO}/scripts/stage_bundle.sh" "${dir}" "${config}"
        DEPENDS ${assets} "${config}" "${OPENCLAW_REPO}/scripts/stage_bundle.sh"
                "${OPENCLAW_REPO}/ThirdParty/Fonts/EBGaramond/EBGaramond-ReClaw.ttf"
        COMMENT "Staging the bundled files in ${dir}"
        VERBATIM)
    add_custom_target(${name} ALL DEPENDS ${outputs})
    set(OPENCLAW_BUNDLE_FILES ${outputs} PARENT_SCOPE)
endfunction()
