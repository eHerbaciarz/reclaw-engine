"""Reduce FFmpeg n6.1.2's static transform tables in the portable build only."""
from pathlib import Path
import re
import sys


def prepare(source, build):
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
    # all sizes through 65536. Fail on an unexpected FFmpeg source layout.
    for power in range(17, 22):
        size = 1 << power
        for pattern in (rf'SR_TABLE\({size}\)', rf'DECL_SR_CODELET\({size},',
                        rf'&TX_NAME\(ff_tx_fft{size}_ns_def\)'):
            text, count = re.subn(r'(?m)^[ \t]*' + pattern + r'.*\n', '', text)
            if count != 1:
                raise ValueError(f'Unexpected FFmpeg transform definition: {pattern}')
    # The generic factorization path may still request a larger length.
    index = 'int idx = factor_2 - 3;'
    if text.count(index) != 1 or 'SR_TABLE(65536)' not in text:
        raise ValueError('Unexpected FFmpeg table initialization')
    text = text.replace(index, 'int idx = FFMIN(factor_2 - 3, (int)FF_ARRAY_ELEMS(sr_tabs_init_funcs) - 1);')
    (out / 'tx_template.c').write_text(text, encoding='utf-8')
    for name in ('tx_double.c', 'tx_float.c', 'tx_int32.c'):
        unit = (src / name).read_text(encoding='utf-8')
        if '#include "tx_template.c"' not in unit:
            raise ValueError(f'Unexpected FFmpeg include in {name}')
        (out / name).write_text(unit.replace('"tx_priv.h"', '"libavutil/tx_priv.h"'), encoding='utf-8')


if __name__ == '__main__':
    prepare(*sys.argv[1:])
