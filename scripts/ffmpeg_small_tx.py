"""Reduce FFmpeg n6.1.2's static transform tables in the portable build only."""
from pathlib import Path
import re
import struct
import sys


def prepare(source, build, max_power=16, platform=None):
    # FFmpeg's out-of-tree makefiles prefer local .c files over VPATH.
    # Never edit the shared sources used by other platforms.
    src = Path(source).resolve() / 'libavutil'
    out = Path(build).resolve() / 'libavutil'
    if src == out:
        raise ValueError('FFmpeg requires a separate build directory')
    out.mkdir(exist_ok=True)
    text = (src / 'tx_template.c').read_text(encoding='utf-8')
    # AAC/MP3 do not require the huge split-radix transforms. Remove the
    # storage, implementations and dispatch entries together, retaining
    # all sizes through 8192 on PS2/DC and 65536 on the other consoles.
    max_power = int(max_power)
    if max_power not in (13, 16):
        raise ValueError('Unexpected transform limit')
    for power in range(max_power + 1, 22):
        size = 1 << power
        for pattern in (rf'SR_TABLE\({size}\)', rf'DECL_SR_CODELET\({size},',
                        rf'&TX_NAME\(ff_tx_fft{size}_ns_def\)'):
            text, count = re.subn(r'(?m)^[ \t]*' + pattern + r'.*\n', '', text)
            if count != 1:
                raise ValueError(f'Unexpected FFmpeg transform definition: {pattern}')
    # The generic factorization path may still request a larger length.
    index = 'int idx = factor_2 - 3;'
    if text.count(index) != 1 or f'SR_TABLE({1 << max_power})' not in text:
        raise ValueError('Unexpected FFmpeg table initialization')
    text = text.replace(index, 'int idx = FFMIN(factor_2 - 3, (int)FF_ARRAY_ELEMS(sr_tabs_init_funcs) - 1);')
    (out / 'tx_template.c').write_text(text, encoding='utf-8')
    for name in ('tx_double.c', 'tx_float.c', 'tx_int32.c'):
        unit = (src / name).read_text(encoding='utf-8')
        if '#include "tx_template.c"' not in unit:
            raise ValueError(f'Unexpected FFmpeg include in {name}')
        (out / name).write_text(unit.replace('"tx_priv.h"', '"libavutil/tx_priv.h"'), encoding='utf-8')
    if platform == 'switch':
        # AArch64 has a separate NEON dispatch table and a chain of kernels.
        # End the chain at the last retained table. Keep SIMD for real movies.
        arm = out / 'aarch64'
        arm.mkdir(exist_ok=True)
        init = (src / 'aarch64/tx_float_init.c').read_text(encoding='utf-8')
        asm = (src / 'aarch64/tx_float_neon.S').read_text(encoding='utf-8')
        tail = 'SR_TRANSFORM_DEF        65536, 131072\nSR_TRANSFORM_DEF        131072'
        if max_power != 16 or init.count('131072') != 2 or asm.count(tail) != 1:
            raise ValueError('Unexpected FFmpeg AArch64 transform layout')
        (arm / 'tx_float_init.c').write_text(init.replace('131072', '65536'), encoding='utf-8')
        (arm / 'tx_float_neon.S').write_text(asm.replace(tail, 'SR_TRANSFORM_DEF        65536'), encoding='utf-8')


def elf_bss(obj):
    # The consoles use both endian orders and both ELF classes. Reading
    # SHT_NOBITS also covers .sbss and per-symbol sections with -fdata-sections.
    data = obj.read_bytes()
    if data[:4] != b'\x7fELF' or data[4] not in (1, 2) or data[5] not in (1, 2):
        raise ValueError(f'Expected an ELF object: {obj}')
    order = '<' if data[5] == 1 else '>'
    wide = data[4] == 2
    table = struct.unpack_from(order + ('Q' if wide else 'I'), data, 40 if wide else 32)[0]
    stride, count = struct.unpack_from(order + 'HH', data, 58 if wide else 46)
    header = struct.Struct(order + ('IIQQQQIIQQ' if wide else '10I'))
    if stride != header.size or not count or table + stride * count > len(data):
        raise ValueError(f'Invalid section headers: {obj}')
    sections = (header.unpack_from(data, table + i * stride) for i in range(count))
    return sum(s[5] for s in sections if s[1] == 8 and s[2] & 2)


def verify(build):
    total = 0
    for kind in ('double', 'float', 'int32'):
        obj = Path(build) / 'libavutil' / f'tx_{kind}.o'
        size = elf_bss(obj)
        print(f'{obj}: {size} bytes of BSS')
        if not size:
            raise ValueError(f'Missing transform tables in {obj}')
        total += size
    print(f'FFmpeg transform BSS: {total} bytes')
    if total >= 1024 * 1024:
        raise ValueError('FFmpeg transform tables exceed the console budget')


if __name__ == '__main__':
    if sys.argv[1] == '--verify':
        verify(sys.argv[2])
    else:
        prepare(*sys.argv[1:])
