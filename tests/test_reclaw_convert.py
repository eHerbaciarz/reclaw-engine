"""Synthetic fixtures only. Run from the repository root with unittest discover."""
import collections
import io
from pathlib import Path
import struct
import tempfile
import unittest
import wave
import zipfile

from tools import reclaw_convert as c


def archive(image):
    data = bytearray(c.HEADER)
    struct.pack_into('<I', data, 127, 1)
    data.extend(image)
    table = struct.pack('<5I4sI', 0, c.HEADER, len(image), 0, 1, b'DIP\0', 0) + b'FRAME001\0\0'
    for name in (b'IMAGES', b'CLAW'):
        start = len(data)
        data.extend(table)
        table = struct.pack('<4I', 1, start, len(table), 0) + name + b'\0'
    struct.pack_into('<II', data, 131, len(data), len(table))
    return data + table


class Converter(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.src = self.root / 'CLAW.REZ'
        self.out = self.root / 'new'
        self.pid = struct.pack('<4I2i8x', 1, 0, 16, 16, -3, 5) + (bytes(8) + bytes([27])*8)*16
        self.src.write_bytes(archive(self.pid))

    def test_roundtrip(self):
        original = self.src.read_bytes()
        info = c.run(self.src, self.out, 'psp1000')
        self.assertEqual(self.src.read_bytes(), original)
        result = self.out / c.ROOTS['psp1000'] / 'data/CLAW.REZ'
        self.assertEqual(c.sha(result), info['archive']['output_sha256'])
        data = result.read_bytes()
        self.assertEqual(data[64:76], b'RCLW1:11025:')
        _, files = c.index(data)
        self.assertEqual(len(files), 1)
        _, off, size, path = files[0]
        self.assertEqual(path, '/claw/images/frame001.pid')
        pid = data[off:off+size]
        self.assertEqual(struct.unpack_from('<IIii4sHH', pid, 8), (5, 5, -3, 5, b'RCS1', 16, 16))
        self.assertEqual(c.pixels(pid[32:], 25, True), bytes([0, 0, 27, 27, 27])*5)
        with self.assertRaises(ValueError):
            c.run(result, self.root / 'again', 'old3ds')
        self.assertFalse((self.root / 'again').exists())

    def test_lossless(self):
        c.run(self.src, self.out, 'original')
        self.assertEqual((self.out / 'reclaw/data/CLAW.REZ').read_bytes(), self.src.read_bytes())
        with self.assertRaises(ValueError):
            c.run(self.src, self.out, 'ps2')

    def test_indices(self):
        indices = bytes(281) + bytes(range(256))*3 + bytes(127)
        self.assertEqual(c.pixels(c.encode(indices), len(indices), True), indices)
        self.assertEqual(c.pixels(b'\xc4\x06\x0c', 4, False), bytes([6])*4)
        with self.assertRaises(ValueError):
            c.pixels(b'\x08\x01', 8, True)

    def test_keep_interface(self):
        for path in ('/game/images/interface/hud.pid', '/states/menu/images/frame.pid'):
            self.assertEqual(c.convert(self.pid, path, c.PROFILES['ps2'], collections.Counter()), self.pid)

    def test_wav(self):
        data = io.BytesIO()
        with wave.open(data, 'wb') as f:
            f.setparams((2, 2, 22050, 0, 'NONE', ''))
            f.writeframes(struct.pack('<hh', -256, 256)*32)
        raw = data.getvalue()
        for profile in ('new3ds', 'psp'):
            self.assertEqual(c.convert(raw, '/x.wav', c.PROFILES[profile], collections.Counter()), raw)
        with wave.open(io.BytesIO(c.wav_convert(raw, collections.Counter()))) as f:
            self.assertEqual(f.getparams()[:4], (1, 1, 11025, 16))
            self.assertEqual(f.readframes(16), bytes([128])*16)
        loop = raw + b'smpl' + bytes(4)
        self.assertEqual(c.wav_convert(loop, collections.Counter()), loop)

    def test_map(self):
        custom = self.root / 'custom'
        folder = custom / 'Test' / 'LEVEL'
        folder.mkdir(parents=True)
        (custom / 'Test.wwd').write_bytes(b'WWD')
        (folder / 'start.lua').write_bytes(b'-- script')
        (folder / 'frame.pid').write_bytes(self.pid)
        info = c.run(self.src, self.out, 'old3ds', custom)
        self.assertEqual(info['custom']['pid_scaled'], 1)
        output = self.out / c.ROOTS['old3ds'] / 'custom'
        self.assertEqual((output / 'Test.wwd').read_bytes(), b'WWD')
        self.assertEqual((output / 'Test/LEVEL/start.lua').read_bytes(), b'-- script')

    def test_invalid_archive(self):
        self.src.write_bytes(self.src.read_bytes()[:-1])
        with self.assertRaises(ValueError):
            c.run(self.src, self.out, 'wii')
        self.assertEqual(list(self.root.iterdir()), [self.src])

    def test_invalid_package(self):
        package = self.root / 'bad.zip'
        for name in ('../../outside', 'data/CLAW.REZ', 'sub\\..\\x', 'C:/x'):
            with zipfile.ZipFile(package, 'w') as z:
                z.writestr(c.PROGRAMS['psp1000'], b'')
                z.writestr(name, b'')
            with self.assertRaises(ValueError):
                c.run(self.src, self.out, 'psp1000', package=package)
            self.assertFalse(self.out.exists())
            self.assertFalse((self.root / 'outside').exists())
