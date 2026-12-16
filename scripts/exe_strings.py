#!/usr/bin/env python3
"""exe_strings.py - the texts of a release's CLAW.EXE, for ReClaw's translations.

Put it next to the game's CLAW.EXE (the folder of a release, e.g. the German
one) and double-click it, or:
    python exe_strings.py [CLAW.EXE or the game's folder] [--cp cp1251]

It writes exe_strings_<folder>.txt next to the EXE with
  - the string table and the texts of the dialogs and menus (Windows
    resources, always readable),
  - the readable texts of the program's data (messages such as the cheat
    codes' answers), decoded with the release's code page: Russian cp1251,
    Polish cp1250, Japanese cp932, others cp1252 (from the folder name: ...-RU,
    _pl, jp...; --cp sets it).
Only texts, to compare the wording of the port's texts with the original's;
nothing of the game goes into the port. Standard library only.
"""
import os
import re
import struct
import sys

RT_MENU, RT_DIALOG, RT_STRING = 4, 5, 6
CODEPAGES = {"ru": "cp1251", "pl": "cp1250", "cs": "cp1250", "hu": "cp1250",
             "jp": "cp932", "ja": "cp932"}


# ------------------------------------------------------------------ PE file
class PE:
    def __init__(self, data):
        self.d = data
        if data[:2] != b"MZ":
            raise ValueError("not a Windows program (no MZ)")
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[pe:pe + 4] != b"PE\0\0":
            raise ValueError("not a PE file")
        nsec, = struct.unpack_from("<H", data, pe + 6)
        optsize, = struct.unpack_from("<H", data, pe + 20)
        opt = pe + 24
        magic, = struct.unpack_from("<H", data, opt)
        dirs = opt + (96 if magic == 0x10B else 112)
        self.res_rva, self.res_size = struct.unpack_from("<II", data, dirs + 2 * 8)
        self.sections = []
        sec = opt + optsize
        for i in range(nsec):
            name = data[sec:sec + 8].rstrip(b"\0").decode("latin-1")
            vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", data, sec + 8)
            self.sections.append((name, va, max(vsize, rawsize), rawptr, rawsize))
            sec += 40

    def off(self, rva):
        for name, va, size, raw, rawsize in self.sections:
            if va <= rva < va + size:
                return raw + (rva - va)
        return None

    # resources: [(type, id, lang, bytes)]
    def resources(self):
        out = []
        base = self.off(self.res_rva) if self.res_rva else None
        if base is None:
            return out

        def entries(o):
            named, ids = struct.unpack_from("<HH", self.d, o + 12)
            for i in range(named + ids):
                name, target = struct.unpack_from("<II", self.d, o + 16 + i * 8)
                yield name, target

        for t, tt in entries(base):
            if not tt & 0x80000000:
                continue
            for n, nt in entries(base + (tt & 0x7FFFFFFF)):
                if not nt & 0x80000000:
                    continue
                for lang, lt in entries(base + (nt & 0x7FFFFFFF)):
                    if lt & 0x80000000:
                        continue
                    rva, size = struct.unpack_from("<II", self.d, base + lt)
                    o = self.off(rva)
                    if o is not None:
                        out.append((t, n, lang, self.d[o:o + size]))
        return out


def string_table(block_id, data):
    out = []
    o = 0
    for i in range(16):
        if o + 2 > len(data):
            break
        n, = struct.unpack_from("<H", data, o)
        o += 2
        if n:
            out.append(((block_id - 1) * 16 + i, data[o:o + n * 2].decode("utf-16-le", "replace")))
        o += n * 2
    return out


def utf16_texts(data, minimum=2):
    # texts in a dialog / menu resource: they are on even offsets (WORD
    # aligned), so the whole resource is read as UTF-16 and cut at the
    # characters that are not text
    whole = data[:len(data) // 2 * 2].decode("utf-16-le", "replace")
    out = []
    for piece in re.split(r"[\x00-\x1f\ufffd\uffff]+", whole):
        t = piece.strip()
        if len(t) < minimum or not any(c.isalpha() for c in t):
            continue
        # one alphabet per word, as in the program's data
        if all(script_of(c) or c.isdigit() or c in PUNCT for c in t):
            out.append(t)
    return out


# ---------------------------------------------------------- program data
PUNCT = set(" .,!?:;'\"-()%/&+*#=<>[]_\t\u2019\u2026\u00ab\u00bb\u00bf\u00a1")


def script_of(c):
    o = ord(c)
    if c.isascii() and c.isalpha():
        return "latin"
    if 0xC0 <= o <= 0x24F and c.isalpha():
        return "latin"
    if 0x400 <= o <= 0x4FF:
        return "cyrillic"
    if 0x3040 <= o <= 0x30FF or 0x4E00 <= o <= 0x9FFF or 0xFF00 <= o <= 0xFFEF:
        return "cjk"
    return None


def looks_like_text(t):
    """A sentence or a label in one alphabet per word, not bytes of code."""
    if len(t) < 4:
        return False
    letters = 0
    for word in re.split(r"[\s.,!?:;()/\-]+", t):
        scripts = set()
        for c in word:
            if c.isdigit() or c in PUNCT:
                continue
            sc = script_of(c)
            if sc is None:
                return False
            scripts.add(sc)
            letters += 1
        if len(scripts) > 1:
            return False
        # a Latin word: small letters do not come before capitals inside it
        if scripts == {"latin"} and re.search(r"[a-z][A-Z]{2}", word):
            return False
    if letters < len(t) * 0.6:
        return False
    # cjk texts are short words; the others need two words or an ending mark
    if " " not in t.strip() and not re.search(r"[!?.:]$", t) and not any(script_of(c) == "cjk" for c in t):
        return False
    return True


DATA_SECTIONS = (".data", ".rdata", "data", ".const", "_data", ".idata")


def data_texts(pe, codepage, minimum=5):
    """Zero-ended texts in the data sections that look like sentences."""
    out = []
    seen = set()
    for name, va, size, raw, rawsize in pe.sections:
        if name.lower() not in DATA_SECTIONS:
            continue
        chunk = pe.d[raw:raw + rawsize]
        for m in re.finditer(rb"[\x20-\x7e\x80-\xff\t\r\n]{%d,}\x00" % minimum, chunk):
            b = m.group(0)[:-1]
            try:
                t = b.decode(codepage)
            except UnicodeDecodeError:
                continue
            t = t.strip()
            if not looks_like_text(t.replace("\r", " ").replace("\n", " ")):
                continue
            if t not in seen:
                seen.add(t)
                out.append((raw + m.start(), t))
    return out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    cp = None
    if "--cp" in sys.argv:
        i = sys.argv.index("--cp")
        if i + 1 < len(sys.argv):
            cp = sys.argv[i + 1]
            args = [a for a in args if a != cp]
    here = os.path.dirname(os.path.abspath(sys.argv[0]))
    target = os.path.abspath(args[0]) if args else here
    if os.path.isdir(target):
        folder_path = target
        exe = None
        for n in os.listdir(target):
            if n.lower() == "claw.exe":
                exe = os.path.join(target, n)
        if not exe:
            print("No CLAW.EXE in " + target)
            if not args:
                input("Enter...")
            return
    else:
        exe = target
        folder_path = os.path.dirname(exe)
    folder = os.path.basename(folder_path)
    if not cp:
        low = folder.lower()
        for code, page in CODEPAGES.items():
            if re.search(r"(^|[^a-z])%s([^a-z]|$)" % code, low):
                cp = page
        cp = cp or "cp1252"

    data = open(exe, "rb").read()
    pe = PE(data)
    lines = ["Source: %s in %s (%d bytes), code page %s" % (os.path.basename(exe), folder, len(data), cp), ""]
    res = pe.resources()
    strings = []
    for t, n, lang, blob in res:
        if t == RT_STRING:
            strings += [(i, s, lang) for i, s in string_table(n, blob)]
    lines.append("== String table (%d)" % len(strings))
    for i, s, lang in sorted(strings):
        lines.append("  %5d [%04x] %s" % (i, lang, s.replace("\r", "\\r").replace("\n", "\\n")))
    lines.append("")
    for kind, label in ((RT_DIALOG, "Dialog"), (RT_MENU, "Menu")):
        items = [(n, lang, blob) for t, n, lang, blob in res if t == kind]
        lines.append("== %ss (%d)" % (label, len(items)))
        for n, lang, blob in items:
            lines.append("  %s %s [%04x]: %s" % (label.lower(), n, lang, " | ".join(utf16_texts(blob))))
        lines.append("")
    texts = data_texts(pe, cp)
    lines.append("== Texts in the program's data (%d)" % len(texts))
    for off, t in texts:
        lines.append("  %08x %s" % (off, t.replace("\r", "\\r").replace("\n", "\\n")))
    path = os.path.join(folder_path, "exe_strings_%s.txt" % folder)
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")
    print("Written: %s (%d strings, %d texts)" % (path, len(strings), len(texts)))
    if not args:
        input("Enter...")


if __name__ == "__main__":
    main()
