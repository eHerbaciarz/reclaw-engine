#!/bin/bash
# A minimal static FFmpeg for the remastered movies: movies/movie_XX.mp4
# (MP4: H.264 + AAC) and movie_XX.avi (AVI: Xvid / MPEG-4 ASP + MP3) - only
# those demuxers and decoders (libavformat, libavcodec, libavutil; LGPL, no
# GPL parts).
#
#   scripts/build_ffmpeg_min.sh <platform> <prefix> [FFmpeg source]
#   platform: linux | macos | steamdeck | portmaster | windows | msys2 | switch |
#             ps4 | ps3 | vita | 3ds | wiiu | wii | psp | psclassic | ps2 | dreamcast | android-<ABI>
# steamdeck / portmaster use platform/handheld-linux's zig cc (ZIG_TARGET is
# set here), switch needs DEVKITPRO, ps4 the OpenOrbis toolchain (OPENORBIS).
set -e
PLATFORM="$1"; PREFIX="$2"; SRC="${3:-/tmp/ffmpeg-src}"
[ -n "$PLATFORM" ] && [ -n "$PREFIX" ] || { echo "usage: $0 <platform> <prefix> [source]"; exit 1; }
REPO="$(cd "$(dirname "$0")/.." && pwd)"
[ -d "$SRC" ] || git clone -q --depth 1 -b n6.1.2 https://github.com/FFmpeg/FFmpeg "$SRC"
BUILD="$SRC/build-$PLATFORM"
rm -rf "$BUILD"; mkdir -p "$BUILD"; cd "$BUILD"

# PIC only where there are shared objects or PIE (the consoles' loaders
# reject PIC relocations, e.g. Wii U RPX: "Unsupported relocation type 18")
case "$PLATFORM" in vita|3ds|wiiu|wii|psp|ps2|dreamcast) PIC=--disable-pic ;; *) PIC=--enable-pic ;; esac
# newlib targets: uint32_t is unsigned long there, GCC 14 makes the
# resulting pointer mismatches errors
NEWLIB_CF="-Wno-incompatible-pointer-types -Wno-int-conversion"
COMMON=(--prefix="$PREFIX" --enable-static --disable-shared $PIC
    --disable-programs --disable-doc --disable-debug --disable-avdevice --disable-swscale
    --disable-swresample --disable-postproc --disable-avfilter --disable-network
    --disable-everything --enable-protocol=file --enable-demuxer=mov --enable-demuxer=avi
    --enable-decoder=h264 --enable-decoder=aac --enable-parser=h264 --enable-parser=aac
    --enable-decoder=mpeg4 --enable-parser=mpeg4video
    --enable-decoder=mp3 --enable-parser=mpegaudio
    --disable-iconv --disable-zlib --disable-bzlib --disable-lzma --disable-xlib --disable-sdl2
    --disable-vaapi --disable-vdpau --disable-vulkan --disable-cuda-llvm --disable-ffnvcodec
    --disable-autodetect)
HL="$REPO/platform/handheld-linux"

case "$PLATFORM" in
  android-*)
    : "${ANDROID_NDK_HOME:?set ANDROID_NDK_HOME to the Android NDK directory}"
    BIN="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin"
    case "$PLATFORM" in
      android-arm64-v8a)   ARCH=aarch64; TRIPLE=aarch64-linux-android ;;
      android-armeabi-v7a) ARCH=arm; TRIPLE=armv7a-linux-androideabi ;;
      android-x86_64)      ARCH=x86_64; TRIPLE=x86_64-linux-android ;;
      *) echo "Unsupported ABI: $PLATFORM" >&2; exit 1 ;;
    esac
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=android --arch="$ARCH" \
        --cc="$BIN/${TRIPLE}21-clang" --cxx="$BIN/${TRIPLE}21-clang++" \
        --ar="$BIN/llvm-ar" --ranlib="$BIN/llvm-ranlib" --nm="$BIN/llvm-nm" \
        --strip="$BIN/llvm-strip" --enable-pthreads --disable-x86asm --disable-symver ;;
  linux)
    ../configure "${COMMON[@]}" --enable-pthreads --disable-x86asm ;;
  macos)
    ../configure "${COMMON[@]}" --enable-pthreads --disable-x86asm ;;
  msys2)
    # (Windows, inside MSYS2's MINGW64 shell)
    ../configure "${COMMON[@]}" --target-os=mingw32 --enable-w32threads --disable-x86asm ;;
  steamdeck|portmaster)
    if [ "$PLATFORM" = steamdeck ]; then export ZIG_TARGET=x86_64-linux-gnu.2.31; ARCH=x86_64; EXTRA=(--disable-x86asm)
    else export ZIG_TARGET=aarch64-linux-gnu.2.27; ARCH=aarch64; EXTRA=(); fi
    ../configure "${COMMON[@]}" "${EXTRA[@]}" --enable-cross-compile --target-os=linux --arch=$ARCH \
        --cc="$HL/zig-cc" --cxx="$HL/zig-c++" --ar="$HL/zig-ar" --ranlib="$HL/zig-ranlib" \
        --nm=llvm-nm-18 --strip=llvm-strip-18 --enable-pthreads ;;
  psclassic)
    export ZIG_TARGET=arm-linux-gnueabihf.2.23
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=linux --arch=arm \
        --cc="$HL/zig-cc" --cxx="$HL/zig-c++" --ar="$HL/zig-ar" --ranlib="$HL/zig-ranlib" \
        --nm=llvm-nm --strip=llvm-strip --enable-pthreads --disable-asm ;;
  wii)
    : "${DEVKITPRO:?set DEVKITPRO}"
    export PATH="$DEVKITPRO/devkitPPC/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=ppc --cpu=750 \
        --cross-prefix=powerpc-eabi- --disable-pthreads --disable-asm --disable-altivec --disable-runtime-cpudetect --enable-small \
        --extra-cflags="-DGEKKO -mrvl -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/libogc/include $NEWLIB_CF" \
        --extra-ldflags="-mrvl -L$DEVKITPRO/libogc/lib/wii" --extra-libs="-logc -lm" ;;
  psp)
    : "${PSPDEV:?set PSPDEV}"
    sdk="$(psp-config --pspsdk-path)"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=mips --cpu=generic \
        --cross-prefix=psp- --disable-pthreads --disable-asm --disable-runtime-cpudetect --enable-small \
        --disable-mipsfpu --disable-mips32r2 --disable-mipsdsp --disable-mipsdspr2 --disable-msa --disable-mmi \
        --extra-cflags="-G0 -I$sdk/include $NEWLIB_CF" --extra-ldflags="-L$sdk/lib" ;;
  windows)
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=mingw32 --arch=x86_64 \
        --cross-prefix=x86_64-w64-mingw32- --enable-w32threads ;;
  switch)
    : "${DEVKITPRO:?set DEVKITPRO}"
    export PATH="$DEVKITPRO/devkitA64/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=aarch64 \
        --cross-prefix=aarch64-none-elf- --enable-pthreads \
        --extra-cflags="-D__SWITCH__ -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -I$DEVKITPRO/libnx/include -I$DEVKITPRO/portlibs/switch/include" \
        --extra-ldflags="-specs=$DEVKITPRO/libnx/switch.specs -march=armv8-a+crc+crypto -mtp=soft -fPIE -L$DEVKITPRO/libnx/lib -L$DEVKITPRO/portlibs/switch/lib" \
        --extra-libs="-lnx" --disable-runtime-cpudetect ;;
  ps4)
    : "${OPENORBIS:?source ps4vars.sh}"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=freebsd --arch=x86_64 --disable-x86asm \
        --cc="$OPENORBIS/bin/clang" --ar="$OPENORBIS/bin/llvm-ar" --ranlib="$OPENORBIS/bin/llvm-ranlib" \
        --nm="$OPENORBIS/bin/llvm-nm" --strip="$OPENORBIS/bin/llvm-strip" --enable-pthreads \
        --extra-cflags="--target=x86_64-pc-freebsd12-elf -D__PS4__ -D__OPENORBIS__ -isysroot $OPENORBIS -isystem $OPENORBIS/include -fPIC" \
        --extra-ldflags="--target=x86_64-pc-freebsd12-elf -fuse-ld=lld -nostdlib -L$OPENORBIS/lib" \
        --disable-linux-perf ;;
  ps3)
    # PSL1GHT (Cell PPU, 64-bit big-endian PowerPC with AltiVec); no pthreads:
    # one decoding thread
    : "${PS3DEV:?set PS3DEV}"
    export PSL1GHT="${PSL1GHT:-$PS3DEV}" PATH="$PS3DEV/ppu/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=ppc64 --cpu=cell \
        --cross-prefix=ppu- --disable-pthreads --enable-altivec --disable-runtime-cpudetect \
        --extra-cflags="-D__PSL1GHT__ -mcpu=cell -maltivec -I$PS3DEV/ppu/include -I$PS3DEV/portlibs/ppu/include" \
        --extra-ldflags="-L$PS3DEV/ppu/lib -L$PS3DEV/portlibs/ppu/lib" ;;
  vita)
    : "${VITASDK:?set VITASDK}"
    export PATH="$VITASDK/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=arm --cpu=cortex-a9 \
        --cross-prefix=arm-vita-eabi- --disable-pthreads --enable-neon --disable-runtime-cpudetect \
        --extra-cflags="-D__vita__ -mfpu=neon -mfloat-abi=hard $NEWLIB_CF" ;;
  3ds)
    : "${DEVKITPRO:?set DEVKITPRO}"
    export PATH="$DEVKITPRO/devkitARM/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=arm --cpu=mpcore \
        --cross-prefix=arm-none-eabi- --disable-pthreads --disable-asm --disable-runtime-cpudetect \
        --extra-cflags="-D__3DS__ -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -I$DEVKITPRO/libctru/include $NEWLIB_CF" \
        --extra-ldflags="-specs=3dsx.specs -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -L$DEVKITPRO/libctru/lib" \
        --extra-libs="-lctru" ;;
  wiiu)
    : "${DEVKITPRO:?set DEVKITPRO}"
    export PATH="$DEVKITPRO/devkitPPC/bin:$PATH"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=ppc --cpu=750 \
        --cross-prefix=powerpc-eabi- --disable-pthreads --disable-asm --disable-altivec --disable-runtime-cpudetect \
        --extra-cflags="-D__WIIU__ -mcpu=750 -meabi -mhard-float -I$DEVKITPRO/wut/include $NEWLIB_CF" ;;
  ps2)
    # EE (MIPS R5900): plain C, no MIPS extensions; single-precision FPU only
    : "${PS2SDK:?set PS2SDK}"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=mips --cpu=generic \
        --cross-prefix=mips64r5900el-ps2-elf- --disable-pthreads --disable-asm --disable-runtime-cpudetect \
        --disable-mipsfpu --disable-mips32r2 --disable-mipsdsp --disable-mipsdspr2 --disable-msa --disable-mmi \
        --enable-small --extra-cflags="-ffunction-sections -fdata-sections -D_EE -G0 -I$PS2SDK/ee/include -I$PS2SDK/common/include $NEWLIB_CF" ;;
  dreamcast)
    # KallistiOS (SH-4): its compiler wrappers carry the flags
    : "${KOS_BASE:?source environ.sh}"
    ../configure "${COMMON[@]}" --enable-cross-compile --target-os=none --arch=sh4 \
        --cc=kos-cc --ar=kos-ar --ranlib=kos-ranlib --nm=sh-elf-nm --strip=sh-elf-strip \
        --disable-pthreads --disable-asm --disable-runtime-cpudetect \
        --enable-small --extra-cflags="-ffunction-sections -fdata-sections -D_arch_dreamcast $NEWLIB_CF" ;;
  *) echo "unknown platform $PLATFORM"; exit 1 ;;
esac
# zig's glibc and the OpenOrbis headers have no <sys/sysctl.h> although configure finds sysctl()
case "$PLATFORM" in steamdeck|portmaster|psclassic|ps4) sed -i 's/^#define HAVE_SYSCTL 1/#define HAVE_SYSCTL 0/' config.h ;; esac
tx_power=0
case "$PLATFORM" in
  3ds|psp|wii|vita|ps3|wiiu|switch|psclassic|ps4)
    tx_power=16 ;;
  ps2|dreamcast) tx_power=13 ;;
esac
if [ "$tx_power" != 0 ]; then
    python3 "$REPO/scripts/ffmpeg_small_tx.py" .. . "$tx_power" "$PLATFORM"
fi
make -j"$(nproc)"
if [ "$tx_power" != 0 ]; then
    python3 "$REPO/scripts/ffmpeg_small_tx.py" --verify . > tx-sizes.txt
    cat tx-sizes.txt
fi
make install
echo "FFmpeg (mp4: h264 + aac, avi: mpeg4 + mp3) installed to $PREFIX"
