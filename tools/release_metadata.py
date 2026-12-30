"""Maintain hidden, per-asset release metadata without altering download names."""
import argparse
import hashlib
from pathlib import Path
import re

MARKER = re.compile(r"<!-- reclaw-build:[0-9]{1,10} ([A-Za-z0-9._-]+) sha256:[0-9a-f]{64} -->")


def update_notes(notes, epoch, files):
    if not 0 < epoch <= 9999999999:
        raise ValueError("Invalid build epoch")
    records = {}
    for path in files:
        if not re.fullmatch(r"[A-Za-z0-9._-]+", path.name) or path.name in records:
            raise ValueError(f"Invalid or duplicate asset name: {path.name}")
        sha = hashlib.sha256()
        with path.open('rb') as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b''):
                sha.update(block)
        records[path.name] = f"<!-- reclaw-build:{epoch} {path.name} sha256:{sha.hexdigest()} -->"
    lines = [line for line in notes.splitlines()
             if not ((match := MARKER.fullmatch(line)) and match[1] in records)]
    return '\n'.join(lines).rstrip() + '\n\n' + '\n'.join(records.values()) + '\n'


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('notes', type=Path)
    parser.add_argument('epoch', type=int)
    parser.add_argument('files', nargs='+', type=Path)
    args = parser.parse_args()
    args.notes.write_text(update_notes(args.notes.read_text(encoding='utf-8'), args.epoch, args.files), encoding='utf-8')
