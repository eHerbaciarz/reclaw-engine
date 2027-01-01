"""ReClaw Asset Converter. Python 3.10+, standard library only."""
import argparse
import collections
import hashlib
import io
import json
from pathlib import Path
import re
import shutil
import struct
import sys
import tempfile
import wave
import zipfile

# Scene, actors, mix rate. Only marked REZ files request low-rate PCM.
PROFILES = {
    'psp1000': (33, 33, 11025),
    'psp1000large': (25, 25, 11025),
    'psp1000detail': (33, 42, 11025),
    'psp': (75, 100, 22050),
    'ps2': (50, 75, 11025),
    'dreamcast': (50, 75, 11025),
    'old3ds': (50, 75, 22050),
    'new3ds': (75, 100, 22050),
    'wii': (75, 100, 22050),
    'original': (100, 100, 22050),
}
MARK = b'RCLW1:'
PID_TAG = b'RCS1'
UI = {'interface', 'font', 'cursor', 'points', 'message', 'messages', 'configcontrols',
      'bossbar', 'mappiece', 'devheads', 'monolith', 'ingamemenu', 'gameovermenu'}
RUN = re.compile(rb'[\xc1-\xff].', re.S)
SPANS = re.compile(rb'\x00+|[^\x00]+')
HEADER = 168


def check(ok, message):
    if not ok:
        raise ValueError(message)


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b''):
            digest.update(chunk)
    return digest.hexdigest()


def index(data):
    """Read directory blocks, retaining filename bytes, IDs and timestamps."""
    check(len(data) >= HEADER and data[127:131] == b'\x01\0\0\0', 'Nieobsługiwany format REZ')
    seen = set()
    blocks = []
    entries = []

    def walk(start, length, prefix):
        end = start + length
        check(HEADER <= start <= end <= len(data) and prefix.count('/') < 32, 'Błędny katalog REZ')
        if length:
            check(start not in seen, 'Powtórzony katalog REZ')
            seen.add(start)
        pos = start
        children = []
        while pos < end:
            check(pos + 16 <= end, 'Niepełny wpis REZ')
            kind, off, size = struct.unpack_from('<III', data, pos)
            check(kind in (0, 1) and off + size <= len(data), 'Nieprawidłowy zakres REZ')
            name_start = pos + (16 if kind else 28)
            z = data.find(b'\0', name_start, end)
            check(z >= name_start, 'Brak końca nazwy REZ')
            name = prefix + '/' + data[name_start:z].decode('latin1').lower()
            if kind:
                walk(off, size, name)
            else:
                ext = data[pos+20:pos+24].rstrip(b'\0')[::-1].decode('latin1').lower()
                name += '.' + ext
                entries.append((pos, off, size, name))
            children.append((pos, kind, off, size))
            pos = z + (1 if kind else 2)
        check(pos == end, 'Niezgodny rozmiar katalogu REZ')
        blocks.append((start, length, children))

    walk(*struct.unpack_from('<II', data, 131), '')
    check(entries, 'Puste archiwum')
    return blocks, entries


def pixels(pid, count, compressed):
    """Return original palette indices. Palette index zero is transparent in libwap."""
    if not compressed:
        # Count expansion before allocating when reading third-party images.
        size = len(pid)
        for match in RUN.finditer(pid):
            size += match[0][0] - 194
            check(size <= 3 * count + 32, 'Za długi strumień PID')
        # Some official files have a trailing form feed after the image.
        if size == count + 1 and pid.endswith(b'\x0c'):
            pid = pid[:-1]
            size -= 1
        check(size == count, 'Niezgodna długość PID')
        return RUN.sub(lambda m: m[0][1:] * (m[0][0] - 192), pid)
    out = bytearray()
    at = 0
    while at < len(pid) and len(out) < count:
        n = pid[at]
        at += 1
        if n > 128:
            out.extend(bytes(n - 128))
        else:
            check(at + n <= len(pid), 'Ucięta seria PID')
            out.extend(pid[at:at+n])
            at += n
    check(len(out) == count and pid[at:] in (b'', b'\x0c'), 'Nieprawidłowa długość PID')
    return out


def encode(indices):
    result = bytearray()
    for m in SPANS.finditer(indices):
        s = m[0]
        if s[0]:
            for i in range(0, len(s), 128):
                part = s[i:i+128]
                result.append(len(part))
                result.extend(part)
        else:
            full, tail = divmod(len(s), 127)
            result.extend(b'\xff' * full)
            if tail:
                result.append(128 + tail)
    return result


def scale_for(path, scene, actors):
    tokens = path.lower().strip('/').split('/')
    if any('menu' in part or part in UI for part in tokens) or tokens[0] == 'states':
        return 100
    if 'tiles' in tokens:
        return scene
    if 'images' not in tokens:
        return 100
    if tokens[0] == 'claw':
        return actors
    if tokens[0] == 'game':
        return scene if any('glitter' in p or 'explo' in p for p in tokens) else actors
    if tokens[0].startswith('level') and any(part in ('rope', 'water', 'beachwaves') for part in tokens):
        return scene
    if tokens[-1].startswith('frame'):
        return actors
    return scene


# Percentages for scene and actors, measured on the campaign with the MPG port.
# Unknown directories (including loose custom assets) retain the 33% budget.
DETAIL_LEVELS = {
    f'level{i}': (33, 33) if i in (8, 9, 13) else (33, 50) if i in (6, 7, 14) else (50, 50)
    for i in range(1, 15)
}


def image_scale(path, profile):
    scene, actors = profile[:2]
    if profile == PROFILES['psp1000detail']:
        root = path.strip('/').split('/', 1)[0].lower()
        if root != 'claw':
            scene, actors = DETAIL_LEVELS.get(root, (33, 33))
    return scale_for(path, scene, actors)


def shrink(src, w, h, dw, dh, thin=False):
    # Centre samples never blend palette entries. Keep very thin rope segments.
    xs = [(2*x+1)*w // (2*dw) for x in range(dw)]
    dst = bytearray()
    for y in range(dh):
        iy = (2*y+1)*h // (2*dh)
        row = src[iy*w:(iy+1)*w]
        line = bytearray(row[x] for x in xs)
        if thin and not any(line):
            for source_y in range(y*h//dh, (y+1)*h//dh):
                alt = src[source_y*w:(source_y+1)*w]
                if any(alt):
                    for x, color in enumerate(alt):
                        if color:
                            line[x*dw//w] = color
                    break
        dst.extend(line)
    return dst


def pid_convert(raw, path, profile, stats):
    check(len(raw) >= 32, 'Zbyt krótki PID')
    flags, w, h = struct.unpack_from('<III', raw, 4)
    check(raw[24:28] != PID_TAG, 'Ten PID jest już pomniejszony')
    percent = image_scale(path, profile)
    if percent == 100 or min(w, h) < 12 or max(w, h) > 4096 or flags & 128 or raw[24:32] != bytes(8):
        stats['pid_kept'] += 1
        return raw
    dw, dh = (max(1, (v*percent+50)//100) for v in (w, h))
    if (dw, dh) == (w, h):
        return raw
    pix = pixels(raw[32:], w*h, flags & 32)
    scaled = shrink(pix, w, h, dw, dh, '/rope/' in path)
    if not any(scaled) and any(pix):
        stats['pid_kept'] += 1
        return raw
    head = bytearray(raw[:32])
    struct.pack_into('<III', head, 4, flags | 32, dw, dh)
    struct.pack_into('<4sHH', head, 24, PID_TAG, w, h)
    packed = encode(scaled)
    check(pixels(packed, dw*dh, True) == scaled, 'Niezgodność indeksów po kompresji')
    stats['pid_scaled'] += 1
    stats['pixels_before'] += w*h
    stats['pixels_after'] += dw*dh
    return head + packed


def wav_convert(raw, stats):
    try:
        with wave.open(io.BytesIO(raw)) as f:
            ch, b, hz, n = f.getparams()[:4]
            if ch not in (1, 2) or b not in (1, 2) or hz <= 11025 or not n or hz > 96000:
                return raw
            data = f.readframes(n)
            if len(data) != ch*b*n:
                return raw
    except (wave.Error, EOFError, struct.error):
        return raw
    # Preserve files carrying loops, cue points or vendor chunks verbatim.
    i = 12
    while i + 8 <= len(raw):
        if raw[i:i+4] not in (b'fmt ', b'fact', b'data'):
            return raw
        size = struct.unpack_from('<I', raw, i+4)[0]
        i += 8 + size + size % 2
    if hz == 22050 and b == 1 and ch == 1:
        samples = bytes((x+y+1)//2 for x, y in zip(data[::2], data[1::2]))
    else:
        if b == 2:
            data = bytes(x ^ 128 for x in data[1::2])
        if ch == 2:
            data = bytes((x+y+1)//2 for x, y in zip(data[::2], data[1::2]))
        samples = bytearray()
        for idx in range(n*11025//hz):
            start, end = idx*hz//11025, (idx+1)*hz//11025
            samples.append(sum(data[start:end])//(end-start))
    if not samples:
        return raw
    result = io.BytesIO()
    with wave.open(result, 'wb') as f:
        f.setparams((1, 1, 11025, 0, 'NONE', ''))
        f.writeframes(samples)
    stats['wav_reduced'] += 1
    stats['wav_before'] += len(raw)
    stats['wav_after'] += result.tell()
    return result.getvalue()


def convert(raw, path, profile, stats):
    path = path.lower()
    try:
        if path.endswith('.pid'):
            return pid_convert(raw, path, profile, stats)
        if path.endswith('.wav') and profile[2] == 11025:
            return wav_convert(raw, stats)
        if path.endswith('.wwd'):
            stats['wwd_retained'] += 1
        return raw
    except ValueError as exc:
        raise ValueError(f'{path} — {exc}') from exc


def make_rez(source, target, profile, notify):
    data = source.read_bytes()
    check(data[64:70] != MARK, 'Wybierz oryginalny CLAW.REZ. Ten plik był już konwertowany.')
    blocks, files = index(data)
    before = hashlib.sha256(data).hexdigest()
    stats = collections.Counter()
    if profile == PROFILES['original']:
        target.write_bytes(data)
        return {'files': len(files), 'source_sha256': before, 'output_sha256': before,
                'input_bytes': len(data), 'output_bytes': len(data)}
    opts = {}
    dirs = {}
    head = bytearray(data[:HEADER])
    head[64:76] = MARK + str(profile[2]).encode('ascii') + b':'
    digests = []
    with target.open('xb') as f:
        f.write(head)
        for i, (pos, off, size, name) in enumerate(files):
            if i % 256 == 0:
                notify(2 + 77*i//len(files), f'Zasoby gry  {i} / {len(files)}')
            blob = convert(data[off:off+size], name, profile, stats)
            opts[pos] = f.tell(), len(blob)
            digests.append((name, hashlib.sha256(blob).digest()))
            f.write(blob)
        struct.pack_into('<I', head, 143, f.tell())
        for start, size, children in blocks:
            table = bytearray(data[start:start+size])
            for pos, kind, child, length in children:
                ref = (dirs[child], length) if kind else opts[pos]
                struct.pack_into('<II', table, pos-start+4, *ref)
            dirs[start] = f.tell()
            f.write(table)
        struct.pack_into('<II', head, 131, dirs[blocks[-1][0]], blocks[-1][1])
        f.seek(0)
        f.write(head)
    length = len(data)
    del data
    notify(80, 'Kontrola katalogów i wpisów REZ')
    buf = target.read_bytes()
    _, rebuilt = index(buf)
    check(len(rebuilt) == len(files), 'Brakuje wpisów w wyniku')
    for (_, off, size, name), (old, digest) in zip(rebuilt, digests):
        check(old == name and hashlib.sha256(buf[off:off+size]).digest() == digest,
              f'Błędny wpis w wyniku {name}')
    return dict(stats, files=len(files), source_sha256=before, output_sha256=hashlib.sha256(buf).hexdigest(),
                input_bytes=length, output_bytes=len(buf))


ROOTS = {'psp1000': 'PSP/GAME/RECLAW', 'psp': 'PSP/GAME/RECLAW', 'ps2': 'reclaw',
         'dreamcast': 'reclaw-dreamcast/disc', 'old3ds': '3ds/reclaw', 'new3ds': '3ds/reclaw',
         'wii': 'apps/reclaw', 'original': 'reclaw'}
PROGRAMS = {'psp1000': 'PSP/GAME/RECLAW/EBOOT.PBP', 'psp': 'PSP/GAME/RECLAW/EBOOT.PBP',
            'ps2': 'reclaw/reclaw.elf', 'dreamcast': 'reclaw-dreamcast/disc/1ST_READ.BIN',
            'old3ds': '3ds/reclaw/reclaw.3dsx', 'new3ds': '3ds/reclaw/reclaw.3dsx',
            'wii': 'apps/reclaw/boot.dol'}


for mapping in (ROOTS, PROGRAMS):
    mapping['psp1000detail'] = mapping['psp1000']
    mapping['psp1000large'] = mapping['psp1000']


def unpack_package(path, destination, profile):
    """Only add files from an explicitly selected port package to an empty staging directory."""
    with zipfile.ZipFile(path) as z:
        check(PROGRAMS.get(profile) in z.namelist(), 'Paczka ZIP nie pasuje do profilu konsoli')
        check(sum(m.file_size for m in z.infolist()) < 512 * 1024**2, 'Zbyt duża paczka portu')
        for item in z.infolist():
            parts = item.filename.rstrip('/').split('/')
            check(all(p and p not in ('.', '..') and p == p.rstrip('. ') and ':' not in p
                      and '\\' not in p and not re.fullmatch(r'(?i)(con|prn|aux|nul|com\d|lpt\d)(\..*)?', p)
                      for p in parts), 'Nieprawidłowa ścieżka w ZIP')
            file = destination.joinpath(*parts)
            check(not file.name.lower().endswith(('.rez', '.fec')), 'ZIP zawiera dane gry')
            if item.is_dir():
                file.mkdir(parents=True, exist_ok=True)
            else:
                file.parent.mkdir(parents=True, exist_ok=True)
                with z.open(item) as src, file.open('xb') as dst:
                    shutil.copyfileobj(src, dst)


def custom_files(custom):
    if not custom:
        return []
    if custom.is_dir():
        maps = sorted(p for p in custom.iterdir() if p.suffix.lower() == '.wwd' and p.is_file())
    else:
        maps = [custom]
    check(maps, 'Nie znaleziono plansz WWD w katalogu')
    todo = []
    for m in maps:
        check(m.is_file() and m.suffix.lower() == '.wwd' and not m.is_symlink(),
              'Wybierz plik WWD lub katalog zawierający plansze')
        todo.append((m, Path(m.name)))
        folder = m.with_suffix('')
        if folder.is_dir():
            check(not folder.is_symlink() and folder.resolve().parent == m.parent.resolve(),
                  'Folder planszy nie może być dowiązaniem')
            for f in folder.rglob('*'):
                check(not f.is_symlink() and f.resolve().is_relative_to(folder.resolve()),
                      'Niedozwolone dowiązanie w folderze planszy')
                if f.is_file():
                    todo.append((f, f.relative_to(m.parent)))
    return todo


def run(rez, out, name, custom=None, package=None, notify=lambda n, s: None, *, experimental_menu=False):
    check(not experimental_menu or custom, 'Aby włączyć menu eksperymentalne, wybierz planszę WWD.')
    profile = PROFILES[name]
    rez = Path(rez).expanduser().resolve(strict=True)
    out = Path(out).expanduser().resolve()
    check(rez.is_file(), 'Wybierz plik CLAW.REZ')
    check(not out.exists(), 'Wybierz nowy folder wynikowy. Istniejące pliki pozostaną bez zmian.')
    custom = Path(custom).expanduser().resolve(strict=True) if custom else None
    if custom:
        root = custom if custom.is_dir() else custom.with_suffix('')
        check(not out.is_relative_to(root), 'Wynik musi znajdować się poza katalogiem plansz')
    notify(0, 'Sprawdzanie plików')
    todo = custom_files(custom)
    out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='.reclaw-', dir=out.parent) as tmp:
        stage = Path(tmp) / 'bundle'
        stage.mkdir()
        if package:
            unpack_package(package, stage, name)
        game = stage / ROOTS[name]
        data = game / 'data'
        data.mkdir(parents=True, exist_ok=True)
        for folder in ('movies', 'save', 'custom'):
            (game / folder).mkdir(exist_ok=True)
        if experimental_menu:
            check(not (game / 'save/port_settings.txt').exists(),
                  'Paczka zawiera ustawienia. Wyłącz opcję menu, aby zachować plik port_settings.txt.')
            # Only inside a new staging directory. Never replace settings supplied by a port.
            with (game / 'save/port_settings.txt').open('x', encoding='ascii', newline='\n') as settings:
                settings.write('experimental=1\n')
        stats = make_rez(rez, data / 'CLAW.REZ', profile, notify)
        extra = collections.Counter()
        custom_profile = PROFILES['psp1000'] if name == 'psp1000detail' else profile
        largest_block = 0
        for i, (src, rel) in enumerate(todo):
            if i % 16 == 0:
                notify(82 + i*16//len(todo), f'Plansze własne  {i} / {len(todo)}')
            dst = game / 'custom' / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            with dst.open('xb') as dest:
                if src.suffix.lower() in ('.pid', '.wav') and name != 'original':
                    path = '/' + '/'.join(rel.parts[1:]).lower()
                    if path.startswith('/level/') and '/images/' not in path:
                        path = '/level/images/' + path[7:]
                    dest.write(convert(src.read_bytes(), path, custom_profile, extra))
                else:
                    with src.open('rb') as f:
                        if src.suffix.lower() == '.wwd':
                            # The inflated payload and decoded structures coexist during loading.
                            head = f.read(748)
                            dest.write(head)
                            if len(head) == 748 and struct.unpack_from('<I', head)[0] == 1524:
                                largest_block = max(largest_block, struct.unpack_from('<I', head, 744)[0])
                            extra['wwd_retained'] += 1
                        shutil.copyfileobj(f, dest)
        report = {'version': 1, 'profile': name, 'scene_percent': profile[0], 'actor_percent': profile[1],
                  'wav_target_hz': profile[2] if profile[2] == 11025 else None,
                  'package': Path(package).name if package else None,
                  'package_sha256': sha(Path(package)) if package else None,
                  'archive': stats, 'custom': dict(extra, files=len(todo))}
        if custom:
            report['custom']['experimental_menu_requested'] = experimental_menu
            report['custom']['largest_wwd_block_bytes'] = largest_block
        if name == 'psp1000detail':
            report['player_percent'] = profile[1]
            report['level_scales'] = {key: {'scene_percent': scene, 'actor_percent': actors}
                                      for key, (scene, actors) in DETAIL_LEVELS.items()}
            report['other_percent'] = 33
        notify(99, 'Weryfikacja plików źródłowych')
        check(sha(rez) == stats['source_sha256'], 'Plik wejściowy zmieniono podczas konwersji')
        with (stage / 'conversion.json').open('x', encoding='utf-8') as f:
            json.dump(report, f, ensure_ascii=False, indent=2)
        check(not out.exists(), 'Katalog wynikowy już istnieje')
        stage.rename(out)
    notify(100, 'Gotowe')
    return report


def summary(report):
    a = report['archive']
    c = report['custom']
    return (f"{a['input_bytes']/1048576:.1f} → {a['output_bytes']/1048576:.1f} MiB   •   "
            f"{a.get('pid_scaled',0)+c.get('pid_scaled',0)} grafik   •   "
            f"{a.get('wav_reduced',0)+c.get('wav_reduced',0)} WAV   •   "
            f"{c.get('wwd_retained',0)} własnych plansz")


LABELS = {'psp1000': 'PSP-1000  ·  32 MB',
          'psp1000large': 'PSP-1000  •  duże plansze (25%)',
          'psp1000detail': 'PSP-1000  ·  więcej szczegółów (test)',
          'psp': 'PSP  ·  64 MB', 'ps2': 'PlayStation 2',
          'old3ds': 'Old Nintendo 3DS', 'new3ds': 'New Nintendo 3DS', 'dreamcast': 'Dreamcast',
          'wii': 'Nintendo Wii', 'original': 'Kopia bez konwersji'}
ZIP_NAMES = {'psp1000': 'psp-mpg', 'psp1000large': 'psp-mpg', 'psp1000detail': 'psp-mpg', 'psp': 'psp', 'ps2': 'ps2-ffmpeg', 'old3ds': '3ds',
             'new3ds': '3ds', 'dreamcast': 'dreamcast-ffmpeg', 'wii': 'wii'}


def gui(check_only=False):
    import os
    import queue
    import threading
    launch = Path.cwd()
    if hasattr(sys, '_MEIPASS'):
        # Resolve bundled Tcl libraries even on Windows hosts with restricted parent directories.
        os.chdir(sys._MEIPASS)
        os.environ.update(TCL_LIBRARY='_tcl_data', TK_LIBRARY='_tk_data')
    import tkinter as tk
    from tkinter import filedialog, messagebox, ttk

    home = Path(sys.executable if getattr(sys, 'frozen', False) else __file__).resolve().parent
    app = tk.Tk()
    if check_only:
        app.withdraw()
    app.title('ReClaw Asset Converter')
    app.minsize(710, 510)
    frame = ttk.Frame(app, padding=(24, 20))
    frame.pack(fill='both', expand=True)
    frame.columnconfigure(0, weight=1)
    ttk.Label(frame, text='ReClaw Asset Converter', font=('Segoe UI', 18, 'bold')).grid(row=0, sticky='w')
    ttk.Label(frame, text='Konsola').grid(row=1, sticky='w', pady=(18, 4))
    combo = ttk.Combobox(frame, values=list(LABELS.values()), state='readonly')
    combo.current(0)
    combo.grid(row=2, sticky='ew', columnspan=2)
    hint = tk.StringVar()
    ttk.Label(frame, textvariable=hint, wraplength=670).grid(row=3, columnspan=2, sticky='w', pady=(6, 8))
    rez, package, custom, out = [tk.StringVar() for _ in range(4)]
    fields = []

    def picker(row, label, var, pattern, folder=False):
        ttk.Label(frame, text=label).grid(row=row, sticky='w', pady=(8, 3))
        entry = ttk.Entry(frame, textvariable=var)
        entry.grid(row=row+1, sticky='ew', padx=(0, 8))

        def choose():
            if folder:
                path = filedialog.askdirectory(initialdir=home, title='Wybierz katalog nadrzędny')
                if path:
                    path = str(free_path(Path(path)))
            else:
                path = filedialog.askopenfilename(initialdir=home, title=label, filetypes=[(pattern, pattern), ('Wszystkie pliki', '*')])
            if path:
                var.set(path)
        button = ttk.Button(frame, text='Wybierz…', command=choose)
        button.grid(row=row+1, column=1, sticky='ew')
        fields.extend([entry, button])
    picker(4, 'Oryginalny plik CLAW.REZ', rez, '*.rez')
    picker(6, 'Paczka silnika ZIP z obsługą konwersji  ·  opcjonalna', package, '*.zip')
    picker(8, 'Plansza WWD  ·  opcjonalnie wpisz ścieżkę do folderu wielu plansz', custom, '*.wwd')
    picker(10, 'Nowy folder wynikowy', out, '', True)
    experimental = tk.BooleanVar(value=False)
    menu_option = ttk.Checkbutton(frame, variable=experimental,
                                  text='Włącz menu eksperymentalne dla własnych plansz (experimental=1, także inne opcje testowe)')
    menu_option.grid(row=12, columnspan=2, sticky='w', pady=(10, 0))
    fields.append(menu_option)
    bar = ttk.Progressbar(frame, maximum=100)
    bar.grid(row=13, columnspan=2, sticky='ew', pady=(12, 6))
    status = tk.StringVar(value='Pliki źródłowe pozostaną bez zmian.')
    ttk.Label(frame, textvariable=status, wraplength=520).grid(row=14, sticky='w')
    events = queue.Queue()
    busy = False

    def profile():
        return list(LABELS)[combo.current()]

    def free_path(parent):
        base = parent / ('ReClaw-' + profile())
        target = base
        n = 1
        while target.exists():
            n += 1
            target = parent / (base.name + '-' + str(n))
        return target

    def selected(event=None):
        p = profile()
        s, a, rate = PROFILES[p]
        audio = '11 025 Hz mono' if rate == 11025 else 'oryginalne WAV'
        note = '  •  Wybierz wersję MPG bez FFmpeg.' if p in ('psp1000', 'psp1000large') else ''
        hint.set(f'Otoczenie {s}%  •  Animacje {a}%  •  Interfejs 100%  •  {audio}{note}')
        if p == 'psp1000detail':
            hint.set('Gracz 42%  ·  Plansze 33–50%  ·  Interfejs 100%  ·  11 025 Hz mono  ·  Wersja MPG')
        filename = 'reclaw-' + ZIP_NAMES.get(p, '') + '.zip'
        found = next((base/filename for base in (home, home/'packages') if (base/filename).is_file()), None)
        package.set(str(found) if found and p != 'original' else '')
        out.set(str(free_path(Path(out.get()).parent if out.get() else home/'Wyniki')))

    def toggle(state):
        nonlocal busy
        busy = state
        combo.configure(state='disabled' if state else 'readonly')
        for widget in fields + [start]:
            widget.configure(state='disabled' if state else 'normal')

    def poll():
        while not events.empty():
            value, msg = events.get()
            if value < 0:
                toggle(False)
                status.set('Nie utworzono paczki.')
                messagebox.showerror('Nie udało się utworzyć paczki', msg)
                return
            if value == 101:
                toggle(False)
                status.set(summary(msg))
                dest = str(Path(out.get().strip().strip('"')).expanduser().resolve())
                out.set(str(free_path(Path(dest).parent)))
                messagebox.showinfo('Gotowe', summary(msg) + '\n\n' + dest +
                                    ('' if msg['package'] else '\n\nSame dane. Dodaj je do zgodnej wersji silnika.'))
                if os.name == 'nt':
                    os.startfile(dest)
                return
            bar['value'] = value
            status.set(msg)
        app.after(100, poll)

    def begin():
        def clean(v):
            path = v.get().strip().strip('"')
            return str(launch / Path(path).expanduser()) if path else ''
        if not clean(rez) or not clean(out):
            messagebox.showwarning('Brak ścieżki', 'Wybierz CLAW.REZ i nowy folder wynikowy.')
            return
        out.set(clean(out))
        args = clean(rez), clean(out), profile(), clean(custom), clean(package)
        enable_menu = experimental.get()
        if enable_menu and not clean(custom):
            messagebox.showwarning('Brak planszy', 'Wybierz WWD lub wyłącz menu eksperymentalne.')
            return
        toggle(True)
        bar['value'] = 0

        def worker():
            try:
                result = run(*args, experimental_menu=enable_menu, notify=lambda n, msg: events.put((n, msg)))
                events.put((101, result))
            except Exception as exc:
                events.put((-1, str(exc)))
        threading.Thread(target=worker, daemon=False).start()
        app.after(100, poll)

    start = ttk.Button(frame, text='Utwórz paczkę', command=begin, padding=(12, 8))
    start.grid(row=14, column=1, sticky='ew', pady=(6, 0))
    combo.bind('<<ComboboxSelected>>', selected)
    app.protocol('WM_DELETE_WINDOW', lambda: status.set('Poczekaj na zakończenie konwersji.') if busy else app.destroy())
    for parent in (home, *list(home.parents)[:3]):
        local = parent / 'builds/reclaw-psp/data/CLAW.REZ'
        if local.is_file():
            rez.set(str(local))
            break
    selected()
    if check_only:
        app.update_idletasks()
        app.destroy()
    else:
        app.mainloop()


def main():
    if sys.argv[1:] == ['--check-gui']:
        gui(check_only=True)
        return 0
    if len(sys.argv) == 1 or sys.argv[1:] == ['--gui']:
        gui()
        return 0
    parser = argparse.ArgumentParser(description='ReClaw Asset Converter')
    parser.add_argument('--rez', required=True, type=Path)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--profile', required=True, choices=PROFILES)
    parser.add_argument('--custom', type=Path, help='WWD or a directory of WWD files')
    parser.add_argument('--package', type=Path, help='Compatible ReClaw port ZIP')
    parser.add_argument('--experimental-menu', action='store_true',
                        help='Enable experimental=1 in new bundles with --custom. May expose other test options.')
    args = parser.parse_args()
    try:
        result = run(args.rez, args.output, args.profile, args.custom, args.package,
                     experimental_menu=args.experimental_menu)
        if sys.stdout:
            if hasattr(sys.stdout, 'reconfigure'):
                sys.stdout.reconfigure(errors='replace')
            print(summary(result))
        return 0
    except Exception as exc:
        if sys.stderr:
            print(exc, file=sys.stderr)
        return 1


if __name__ == '__main__':
    raise SystemExit(main())
