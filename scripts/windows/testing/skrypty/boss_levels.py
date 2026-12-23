#!/usr/bin/env python3
# ReClaw - plansze-skroty do bossow (dla oryginalu z CrazyHookiem i dla ReClaw).
#
# Bierze plansze z bossami z Twojego CLAW.REZ (albo z folderu Assets) i zapisuje
# je jako wlasne poziomy w folderze CUSTOM oryginalu, ze startem Clawa tam, gdzie
# stawia go teleport do bossa (BossWarp) - czyli tuz przed walka. Poza punktem
# startu, nazwa i autorem plansza zostaje bez zmian.
#
# Oryginal: Single Player -> Load Custom Level -> "Boss: ..."
# ReClaw:   Single Player -> Wlasne poziomy (reclaw-windows.ps1 podpina mu ten
#           sam folder CUSTOM, wiec obie gry startuja z identycznej planszy).
#
# Pliki powstaja tylko u Ciebie, z Twoich danych gry - nie udostepniaj ich.
#
# Uzycie: boss-levels.bat  (albo: python boss_levels.py [folder oryginalu])
# Tylko biblioteka standardowa Pythona 3.

import os
import struct
import sys

# poziom, nazwa w menu, plik, start (cel teleportu BossWarp z mapy poziomu)
BOSSES = [
    (2, "Boss: Le Rauxe", "BOSS_02_LERAUXE.WWD", (23646, 3947)),
    (4, "Boss: Katherine", "BOSS_04_KATHERINE.WWD", (18429, 1759)),
    (6, "Boss: Wolvington", "BOSS_06_WOLVINGTON.WWD", (34645, 4498)),
    (8, "Boss: Gabriel", "BOSS_08_GABRIEL.WWD", (43058, 5212)),
    (10, "Boss: Marrow", "BOSS_10_MARROW.WWD", (40484, 7245)),
    (12, "Boss: Aquatis", "BOSS_12_AQUATIS.WWD", (37148, 3607)),
    (13, "Boss: Red Tail", "BOSS_13_REDTAIL.WWD", (37176, 2081)),
    (14, "Boss: Omar", "BOSS_14_OMAR.WWD", (41823, 1954)),
]

# naglowek WWD (1524 bajty)
WWD_HEADER_SIZE = 1524
OFF_NAME, LEN_NAME = 16, 64
OFF_AUTHOR, LEN_AUTHOR = 80, 64
OFF_START_X, OFF_START_Y = 720, 724


def rez_index(path):
    """Spis plikow CLAW.REZ: {'level2/worlds/world.wwd': (offset, size)}."""
    files = {}
    with open(path, "rb") as f:
        data = f.read()

    def read_dir(offset, size, prefix):
        pos, end = offset, offset + size
        while pos < end:
            is_dir, off, sz = struct.unpack_from("<III", data, pos)
            if is_dir:
                name_end = data.index(b"\0", pos + 16)
                name = data[pos + 16:name_end].decode("latin-1").lower()
                read_dir(off, sz, prefix + name + "/")
                pos = name_end + 1
            else:
                ext = data[pos + 20:pos + 24].split(b"\0")[0][::-1].decode("latin-1").lower()
                name_end = data.index(b"\0", pos + 28)
                name = data[pos + 28:name_end].decode("latin-1").lower()
                files[prefix + name + "." + ext] = (off, sz)
                pos = name_end + 2   # nazwa, jej zero i jeszcze jedno zero

    root_off, root_size = struct.unpack_from("<II", data, 131)
    read_dir(root_off, root_size, "")
    return files, data


def find_assets_wwd(assets, level):
    """Assets\\LEVELn\\WORLDS\\WORLD.WWD bez wzgledu na wielkosc liter."""
    path = assets
    for part in ("LEVEL%d" % level, "WORLDS", "WORLD.WWD"):
        if not os.path.isdir(path):
            return None
        match = [n for n in os.listdir(path) if n.lower() == part.lower()]
        if not match:
            return None
        path = os.path.join(path, match[0])
    return path


def put_text(buf, off, length, text):
    raw = text.encode("latin-1")[:length - 1]
    buf[off:off + length] = raw + b"\0" * (length - len(raw))


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    if os.path.basename(here).lower() == "skrypty":   # builds\ jest obok batow, poziom wyzej
        here = os.path.dirname(here)
    orig = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "builds", "crazyhook-windows")
    if not os.path.isdir(orig) and os.path.isdir(os.path.join(here, "orginal")):
        orig = os.path.join(here, "orginal")
    if not os.path.isdir(orig):
        sys.exit("Nie ma folderu oryginalu: %s" % orig)

    rez = os.path.join(orig, "CLAW.REZ")
    assets = os.path.join(orig, "Assets")
    rez_files = rez_data = None
    if os.path.isfile(rez) and os.path.getsize(rez) > 1000000:
        rez_files, rez_data = rez_index(rez)
        print("Dane gry: %s" % rez)
    elif os.path.isdir(assets):
        print("Dane gry: %s" % assets)
    else:
        sys.exit("W %s nie ma ani pelnego CLAW.REZ, ani folderu Assets." % orig)

    # folder wlasnych poziomow oryginalu (CUSTOM; jesli jest inaczej napisany - ten)
    custom = os.path.join(orig, "CUSTOM")
    for n in os.listdir(orig):
        if n.lower() == "custom" and os.path.isdir(os.path.join(orig, n)):
            custom = os.path.join(orig, n)
    os.makedirs(custom, exist_ok=True)

    made = 0
    for level, name, file_name, (sx, sy) in BOSSES:
        if rez_files is not None:
            entry = rez_files.get("level%d/worlds/world.wwd" % level)
            wwd = bytearray(rez_data[entry[0]:entry[0] + entry[1]]) if entry else None
        else:
            p = find_assets_wwd(assets, level)
            wwd = bytearray(open(p, "rb").read()) if p else None
        if not wwd or struct.unpack_from("<I", wwd, 0)[0] != WWD_HEADER_SIZE:
            print("  poziom %d: nie znalazlem mapy (WORLD.WWD) - pomijam" % level)
            continue
        put_text(wwd, OFF_NAME, LEN_NAME, name)
        put_text(wwd, OFF_AUTHOR, LEN_AUTHOR, "ReClaw - test bossa")
        struct.pack_into("<ii", wwd, OFF_START_X, sx, sy)
        with open(os.path.join(custom, file_name), "wb") as out:
            out.write(wwd)
        print("  %-20s %s (start %d,%d)" % (name, file_name, sx, sy))
        made += 1

    print("")
    print("Gotowe: %d plansz w %s" % (made, custom))
    print("Oryginal: Single Player -> Load Custom Level. ReClaw: Wlasne poziomy.")


if __name__ == "__main__":
    main()
