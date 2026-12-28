#!/bin/bash
# Run on Linux with the same NDK and minimum API as app/build.gradle.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
export ANDROID_NDK_HOME="${ANDROID_NDK_HOME:-${ANDROID_HOME:?set ANDROID_HOME}/ndk/27.2.12479018}"
OUT="$HERE/build/ffmpeg"
for abi in arm64-v8a armeabi-v7a x86_64; do
    bash "$HERE/../../scripts/build_ffmpeg_min.sh" "android-$abi" "$OUT/$abi" "$OUT/src"
    # Check the minimal build before Gradle packs the native libraries.
    for decoder in MPEG4 MP3 H264 AAC; do
        grep -qx "#define CONFIG_${decoder}_DECODER 1" "$OUT/src/build-android-$abi/config_components.h"
    done
    for demuxer in AVI MOV; do
        grep -qx "#define CONFIG_${demuxer}_DEMUXER 1" "$OUT/src/build-android-$abi/config_components.h"
    done
done
