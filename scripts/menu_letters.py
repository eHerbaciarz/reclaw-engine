#!/usr/bin/env python3
"""ReClaw: where the letters are in the game's menu pictures (stdlib only).

Put it next to your CLAW.REZ (e.g. data/pl/) and double-click it, or:
    python menu_letters.py [CLAW.REZ or the game's folder]

Releases with the data unpacked (a 1 KB CLAW.REZ and an Assets folder) work
too: without menu pictures in CLAW.REZ it reads the Assets folder, then
Custom. The result is menu_letters_<folder>.txt (e.g. menu_letters_de.txt)
and menu_png_<folder>.zip: the same pictures as PNG, for reading the texts
of a release (only for measuring; nothing of the game goes into the port).

For every menu picture (main menu .PCX and pause menu .PID) it writes
menu_letters.txt with numbers only: the picture size, the text lines (rows)
and, for each line, the letter columns (x from-to, top-bottom row, number of
pixels) plus the row/column profiles. No pixels or colours are written - the
game will cut the letters out of your own CLAW.REZ using these numbers.
"""
import os
import struct
import sys
import zipfile
import zlib


# ---------------------------------------------------------------- REZ archive
def rez_index(path):
    index = {}
    with open(path, "rb") as f:
        f.read(127)
        _version, root_off, root_size = struct.unpack("<III", f.read(12))

        def cstr():
            out = bytearray()
            while True:
                c = f.read(1)
                if not c or c == b"\0":
                    return out.decode("latin-1")
                out += c

        def walk(offset, size, prefix):
            cur, remaining = offset, size
            while remaining > 0:
                f.seek(cur)
                (is_dir,) = struct.unpack("<I", f.read(4))
                if is_dir:
                    d_off, d_size, _dt = struct.unpack("<III", f.read(12))
                    name = cstr()
                    used = 16 + len(name) + 1
                    walk(d_off, d_size, prefix + "/" + name.lower())
                else:
                    f_off, f_size, _dt, _fid = struct.unpack("<IIII", f.read(16))
                    ext = f.read(4).split(b"\0")[0][::-1].decode("latin-1").lower()
                    f.read(4)
                    name = cstr()
                    used = 28 + len(name) + 2
                    index[f"{prefix}/{name.lower()}.{ext}"] = (f_off, f_size)
                remaining -= used
                cur += used

        walk(root_off, root_size, "")
    return index


# ---------------------------------------------------------------- pictures
def decode_pcx(data):
    """8-bit PCX -> (width, height, list of rows of palette indexes)."""
    xmin, ymin, xmax, ymax = struct.unpack_from("<HHHH", data, 4)
    planes = data[65]
    bpl = struct.unpack_from("<H", data, 66)[0]
    w, h = xmax - xmin + 1, ymax - ymin + 1
    if data[3] != 8 or planes != 1:
        raise ValueError("not an 8-bit PCX")
    pos, rows = 128, []
    for _ in range(h):
        row = bytearray()
        while len(row) < bpl and pos < len(data):
            b = data[pos]
            pos += 1
            if b >= 0xC0:
                row += bytes([data[pos]]) * (b & 0x3F)
                pos += 1
            else:
                row.append(b)
        rows.append(row[:w])
    return w, h, rows


def decode_pid(data):
    """Claw PID -> (width, height, rows of palette indexes; -1 = transparent)."""
    _desc, flags, w, h = struct.unpack_from("<IIII", data, 0)
    pos = 32
    px = [-1] * (w * h)
    i = 0
    n = w * h
    if flags & 0x20:   # compression
        while i < n and pos < len(data):
            b = data[pos]
            pos += 1
            if b > 128:
                i += b - 128
            else:
                for _ in range(b):
                    if i >= n or pos >= len(data):
                        break
                    px[i] = data[pos]
                    pos += 1
                    i += 1
    else:
        while i < n and pos < len(data):
            b = data[pos]
            pos += 1
            count = 1
            if b > 192:
                count = b - 192
                b = data[pos]
                pos += 1
            for _ in range(count):
                if i >= n:
                    break
                px[i] = b
                i += 1
    return w, h, [px[r * w:(r + 1) * w] for r in range(h)]


def mask_of(kind, w, h, rows):
    if kind == "pid":
        return [[v > 0 for v in r] for r in rows]          # -1 and 0: transparent
    bg = rows[0][0] if h and w else 0
    return [[(v != bg and v != 0) for v in r] for r in rows]


def runs(values, min_gap=1):
    """[(start, end)] of consecutive truthy values (inclusive)."""
    out, start, gap = [], None, 0
    for i, v in enumerate(values):
        if v:
            if start is None:
                start = i
            gap = 0
            end = i
        elif start is not None:
            gap += 1
            if gap >= min_gap:
                out.append((start, end))
                start = None
    if start is not None:
        out.append((start, end))
    return out


def describe(path, kind, data):
    w, h, rows = decode_pcx(data) if kind == "pcx" else decode_pid(data)
    m = mask_of(kind, w, h, rows)
    rowprof = [sum(r) for r in m]
    lines = []
    lines.append("== %s  %dx%d" % (path, w, h))
    lines.append("   rows: " + " ".join(str(c) for c in rowprof))
    for (y0, y1) in runs(rowprof, min_gap=2):
        colprof = [sum(m[y][x] for y in range(y0, y1 + 1)) for x in range(w)]
        lines.append("   line y=%d-%d" % (y0, y1))
        lines.append("     cols: " + " ".join(str(c) for c in colprof))
        for (x0, x1) in runs(colprof):
            ys = [y for y in range(y0, y1 + 1) if any(m[y][x0:x1 + 1])]
            cnt = sum(sum(m[y][x0:x1 + 1]) for y in range(y0, y1 + 1))
            lines.append("     blob x=%d-%d y=%d-%d px=%d" % (x0, x1, ys[0], ys[-1], cnt))
    return lines


MENU_ROOTS = ("states/menu/images/", "game/images/ingamemenu/")


def is_menu_picture(p):
    return ((p.startswith("/states/menu/images/") and p.endswith(".pcx"))
            or (p.startswith("/game/images/ingamemenu/") and p.endswith(".pid")))


def folder_index(root):
    """Unpacked game data (Assets, Custom): the same paths as in CLAW.REZ.

    Paths are taken from STATES/MENU/IMAGES or GAME/IMAGES/INGAMEMENU on, so
    an extra folder level (Assets/CLAW/STATES/...) does not matter."""
    index = {}
    for base, dirs, files in os.walk(root):
        dirs.sort()
        for name in files:
            full = os.path.join(base, name)
            rel = os.path.relpath(full, root).replace(os.sep, "/").lower()
            for r in MENU_ROOTS:
                k = rel.find(r)
                if k == 0 or (k > 0 and rel[k - 1] == "/"):
                    index.setdefault("/" + rel[k:], full)
                    break
    return index


def find_dir(where, name):
    """A sub-folder of <where> by name, any letter case."""
    try:
        for entry in os.listdir(where):
            if entry.lower() == name.lower() and os.path.isdir(os.path.join(where, entry)):
                return os.path.join(where, entry)
    except OSError:
        pass
    return None


# ---------------------------------------------------------------- PNG export
def png_bytes(w, h, rgb_rows):
    """RGB rows (bytes of 3*w) -> PNG file contents (stdlib only)."""
    def chunk(tag, body):
        c = struct.pack(">I", len(body)) + tag + body
        return c + struct.pack(">I", zlib.crc32(tag + body) & 0xFFFFFFFF)
    raw = b"".join(b"\0" + bytes(r) for r in rgb_rows)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def picture_png(kind, data):
    """A menu picture as PNG: PCX in its own colours, PID (no palette in the
    file) as grey levels on black."""
    if kind == "pcx":
        w, h, rows = decode_pcx(data)
        pal = data[-768:] if len(data) > 769 and data[-769] == 12 else bytes(range(256)) * 3
        if len(pal) != 768 or data[-769] != 12:
            pal = b"".join(bytes((i, i, i)) for i in range(256))
        out = [b"".join(pal[v * 3:v * 3 + 3] for v in r) + b"\0\0\0" * (w - len(r)) for r in rows]
    else:
        w, h, rows = decode_pid(data)
        out = [b"".join(bytes((v, v, v)) if v > 0 else b"\0\0\0" for v in r) for r in rows]
    return png_bytes(w, h, out)


def main():
    here = os.path.dirname(os.path.abspath(sys.argv[0]))
    arg = sys.argv[1] if len(sys.argv) > 1 else None
    if arg and os.path.isdir(arg):
        where, rez = os.path.abspath(arg), os.path.join(os.path.abspath(arg), "CLAW.REZ")
    else:
        rez = os.path.abspath(arg) if arg else os.path.join(here, "CLAW.REZ")
        where = os.path.dirname(rez)
    folder = os.path.basename(where)

    out = []
    pictures = {}          # path -> bytes reader
    source = None
    if os.path.isfile(rez):
        try:
            index = rez_index(rez)
        except Exception as e:     # a stub REZ (1 KB) next to unpacked data
            index = {}
            out.append("CLAW.REZ could not be read (%s)" % e)
        wanted = [p for p in index if is_menu_picture(p)]
        out.append("CLAW.REZ: %d bytes, %d files, %d menu pictures"
                   % (os.path.getsize(rez), len(index), len(wanted)))
        if wanted:
            source = "CLAW.REZ"
            for p in wanted:
                off, size = index[p]
                def read(off=off, size=size):
                    with open(rez, "rb") as f:
                        f.seek(off)
                        return f.read(size)
                pictures[p] = read
    else:
        out.append("No CLAW.REZ in " + where)

    # Unpacked data: Assets (the game's own files), then Custom
    if not pictures:
        for name in ("Assets", "Custom"):
            d = find_dir(where, name)
            if not d:
                out.append("No %s folder" % name)
                continue
            index = folder_index(d)
            wanted = [p for p in index if is_menu_picture(p)]
            out.append("%s folder: %d menu pictures" % (name, len(wanted)))
            if wanted:
                source = name + " folder"
                for p in wanted:
                    pictures[p] = (lambda f=index[p]: open(f, "rb").read())
                break

    head = ["Source: %s in %s (%d pictures)" % (source or "nothing", folder, len(pictures))]
    head += out + [""]
    out = head
    if not pictures:
        out.append("No menu pictures found (looked for STATES/MENU/IMAGES/*.PCX and")
        out.append("GAME/IMAGES/INGAMEMENU/*.PID in CLAW.REZ, Assets and Custom).")
        out.append("Folders next to the script:")
        try:
            out += ["  " + e for e in sorted(os.listdir(where)) if os.path.isdir(os.path.join(where, e))]
        except OSError:
            pass
        out.append("")
    for p in sorted(pictures):
        try:
            out += describe(p, "pcx" if p.endswith(".pcx") else "pid", pictures[p]())
        except Exception as e:
            out.append("== %s  error: %s" % (p, e))
        out.append("")
    # menu_letters_<folder>.txt, e.g. menu_letters_de.txt next to data/de/CLAW.REZ
    path = os.path.join(where, "menu_letters_%s.txt" % folder)
    with open(path, "w", encoding="utf-8") as fo:
        fo.write("\n".join(out) + "\n")
    print("Written: " + path)
    # The same pictures as PNG in one ZIP (menu_png_<folder>.zip), to read the
    # texts and letter positions of a release that the numbers alone do not
    # make clear. Only for measuring - nothing of it goes into the port.
    zpath = os.path.join(where, "menu_png_%s.zip" % folder)
    count = 0
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(pictures):
            if "/cursor/" in p:
                continue
            try:
                png = picture_png("pcx" if p.endswith(".pcx") else "pid", pictures[p]())
            except Exception:
                continue
            z.writestr(p.strip("/").replace("/", "_")[:-4] + ".png", png)
            count += 1
    print("Written: %s (%d pictures)" % (zpath, count))
    if len(sys.argv) <= 1:
        input("Enter...")


if __name__ == "__main__":
    main()
