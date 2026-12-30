"""ReClaw desktop updater. Python 3.9+ with Tk. No elevated privileges needed."""
import hashlib
import json
import os
from pathlib import Path
import queue
import re
import shutil
import subprocess
import sys
import tarfile
import tempfile
import threading
import time
import urllib.request
import zipfile

REPO = "eHerbaciarz/reclaw-engine"
# Release asset, local CI package, executable within CI package, destination.
TARGETS = {
    "PS Vita (VPK)": ("reclaw-vita.vpk", "reclaw-vita.zip", "reclaw.vpk", "vpk/reclaw.vpk"),
    "3DS (3DSX)": ("reclaw-3ds.3dsx", "reclaw-3ds.zip", "3ds/reclaw/reclaw.3dsx", "3ds/reclaw/reclaw.3dsx"),
    "3DS (CIA)": ("reclaw-3ds.cia", "reclaw-3ds.zip", "reclaw.cia", "cias/reclaw.cia"),
    "Wii": ("reclaw-wii.dol", "reclaw-wii.zip", "apps/reclaw/boot.dol", "apps/reclaw/boot.dol"),
    "Wii U": ("reclaw-wiiu.wuhb", "reclaw-wiiu.zip", "wiiu/apps/reclaw.wuhb", "wiiu/apps/reclaw.wuhb"),
    "Android": ("reclaw-android.apk", "reclaw-android.zip", "ReClaw.apk", "Download/reclaw-android.apk"),
    "Switch": ("reclaw-switch.nro", "reclaw-switch.zip", "switch/reclaw/reclaw.nro", "switch/reclaw/reclaw.nro"),
    "Windows x64": ("reclaw-windows-x86_64.zip",)*2 + ("ReClaw.exe", "ReClaw.exe"),
    "macOS ARM64": ("reclaw-macos-arm64.zip",)*2 + ("ReClaw.app", "ReClaw.app"),
    "macOS x64": ("reclaw-macos-x86_64.zip",)*2 + ("ReClaw.app", "ReClaw.app"),
    "Linux x64": ("reclaw-linux-x86_64.tar.gz",)*2 + ("openclaw", "openclaw"),
}
HOME = Path(sys.executable if getattr(sys, "frozen", False) else __file__).resolve().parent
LIMIT = 2 * 1024**3


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024**2), b""):
            h.update(chunk)
    return h.hexdigest()


class SecureRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, url):
        if not url.startswith("https://"):
            raise ValueError("Przekierowanie poza HTTPS")
        return super().redirect_request(req, fp, code, msg, headers, url)


def request(url, headers=None):
    if not url.startswith("https://"):
        raise ValueError("Wymagany adres HTTPS")
    return urllib.request.build_opener(SecureRedirect).open(
        urllib.request.Request(url, headers=headers or {}), timeout=25)


def asset_epoch(body, name, digest, label):
    prefix, suffix = '<!-- reclaw-build:', f' {name} {digest} -->'
    epoch = 0
    for line in (body or '').splitlines():
        if not (line.startswith(prefix) and line.endswith(suffix)):
            continue
        value = line[len(prefix):-len(suffix)]
        if not re.fullmatch(r'[0-9]{1,10}', value):
            return 0
        candidate = int(value)
        if not candidate or (epoch and epoch != candidate):
            return 0
        epoch = candidate
    legacy = re.fullmatch(r'reclaw-build:([0-9]{1,10})', label or '')
    return epoch or (int(legacy[1]) if legacy else 0)


def latest(target, experimental=True, installed_epoch=0):
    with request(f"https://api.github.com/repos/{REPO}/releases?per_page=50") as response:
        releases = json.load(response)
    candidates = []
    for release in releases:
        if (release["draft"] or not release["prerelease"] or
                not re.fullmatch(r"v[0-9][A-Za-z0-9._-]{0,38}", release["tag_name"])):
            continue
        for item in release["assets"]:
            if item["name"] == TARGETS[target][0]:
                url = item["browser_download_url"]
                if url != f"https://github.com/{REPO}/releases/download/{release['tag_name']}/{item['name']}":
                    raise ValueError("Nieznany adres paczki")
                epoch = asset_epoch(release.get("body"), item['name'], item.get('digest'), item.get('label'))
                if installed_epoch and epoch <= installed_epoch:
                    continue
                sha = (item.get("digest") or "").removeprefix("sha256:")
                size = item["size"]
                if not re.fullmatch(r"[0-9a-f]{64}", sha) or not 0 < size <= LIMIT:
                    continue
                candidates.append((epoch, release.get("published_at") or "", (release["tag_name"], release["body"] or "", url, sha, size)))
    if candidates:
        return max(candidates, key=lambda c: (c[0], c[1]))[2]
    raise ValueError("Brak wydania na tym kanale dla wybranej platformy.")


def download(url, sha, size, report):
    if not re.fullmatch("[0-9a-f]{64}", sha) or not 0 < size <= LIMIT:
        raise ValueError("Brak poprawnej sumy SHA-256 lub rozmiaru.")
    cache = Path.home() / ".reclaw-downloads"
    cache.mkdir(exist_ok=True)
    file = cache / sha
    start = file.stat().st_size if file.exists() else 0
    if start >= size:
        if start == size and digest(file) == sha:
            return file
        start = 0
    with request(url, {"Range": f"bytes={start}-"} if start else {}) as response:
        if response.status == 200:
            start = 0
        elif response.status != 206 or response.headers.get("Content-Range") != f"bytes {start}-{size-1}/{size}":
            raise ValueError("Serwer nie potwierdził zakresu pobierania.")
        with file.open("ab" if start else "wb") as out:
            while chunk := response.read(256 * 1024):
                if out.tell() + len(chunk) > size:
                    raise ValueError("Plik przekracza deklarowany rozmiar.")
                out.write(chunk)
                report(f"Pobieranie {out.tell()*100//size}%")
    if file.stat().st_size != size:
        raise ValueError("Niepełny plik. Ponów pobieranie.")
    if digest(file) != sha:
        file.unlink()
        raise ValueError("Niezgodna suma SHA-256.")
    return file


def safe(root, name):
    parts = name.split("/")
    if any(p in ("", ".", "..") or p.endswith((" ", ".")) or "\\" in p or ":" in p for p in parts):
        raise ValueError(f"Niepoprawna ścieżka {name}")
    path = root
    for part in parts:
        path /= part
        if path.is_symlink() or path.resolve() != path or (os.path.isreserved(path) if hasattr(os.path, "isreserved") else path.is_reserved()):
            raise ValueError(f"Niedozwolona ścieżka {name}")
    return path


def unpack(package, target, stage, local):
    asset, archive, member, dest = TARGETS[target]
    if "/" in dest:
        out = safe(stage, dest)
        out.parent.mkdir(parents=True)
        if local:
            with zipfile.ZipFile(package) as z, z.open(member) as src, out.open("xb") as f:
                if not 0 < z.getinfo(member).file_size <= LIMIT:
                    raise ValueError("Nieprawidłowy rozmiar")
                shutil.copyfileobj(src, f)
        else:
            shutil.copyfile(package, out)
        return
    linux = archive.endswith(".gz")
    remaining = LIMIT
    with (tarfile.open(package, "r:gz") if linux else zipfile.ZipFile(package)) as z:
        for item in (z if linux else z.infolist()):
            if linux:
                if item.isdir():
                    continue
                if not item.isfile():
                    raise ValueError("Nieobsługiwany typ pliku")
                name, size = item.name, item.size
            else:
                if item.is_dir():
                    continue
                name, size = item.filename, item.file_size
            name = name.removeprefix("reclaw-linux-x86_64/" if linux else "reclaw-windows-x86_64/")
            out = safe(stage, name)
            if name.split("/")[0].lower() in ("data", "movies", "custom", "save", ".reclaw-backups"):
                continue
            remaining -= size
            if remaining < 0:
                raise ValueError("Zbyt duża paczka")
            out.parent.mkdir(parents=True, exist_ok=True)
            with (z.extractfile(item) if linux else z.open(item)) as src, out.open("xb") as f:
                shutil.copyfileobj(src, f)
            if name in ("openclaw", "run.sh", "ReClaw-Start"):
                out.chmod(0o755)
    if not (stage / dest).is_file() or linux and not (stage / "run.sh").is_file():
        raise ValueError("Brak programu w paczce")


def replace(src, dest):
    dest.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=dest.parent, delete=False) as f:
        tmp = Path(f.name)
    try:
        shutil.copyfile(src, tmp)
        shutil.copymode(src, tmp)
        tmp.replace(dest)
    finally:
        tmp.unlink(missing_ok=True)


def history(root, target):
    return safe(root, ".reclaw-backups/" + TARGETS[target][0])


def restore(root, backup):
    backup = safe(root, backup.relative_to(root).as_posix())
    target = next(key for key, spec in TARGETS.items() if spec[0] == backup.parent.name)
    expected = TARGETS[target][3]
    files = json.loads((backup / "files.json").read_text("utf8"))
    for name in files:
        if ("/" in expected and name != expected or
                name.split("/")[0].lower() in ("data", "movies", "custom", "save", ".reclaw-backups")):
            raise ValueError("Nieprawidłowa kopia.")
        safe(root, name)
        if files[name] and not safe(backup, "old/" + name).is_file():
            raise ValueError("Niekompletna kopia.")
    for name, old in files.items():
        dest = safe(root, name)
        if old:
            replace(safe(backup, "old/" + name), dest)
        else:
            dest.unlink(missing_ok=True)
    backup.rename(backup.with_suffix(".restored"))


def install(root, target, package, local, version):
    base = history(root, target)
    base.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        stage = Path(tmp).resolve()
        unpack(package, target, stage, local)
        files = {}
        backup = base / str(time.time_ns())
        backup.mkdir()
        for src in stage.rglob("*"):
            if not src.is_file():
                continue
            name = src.relative_to(stage).as_posix()
            dest = safe(root, name)
            if dest.exists():
                if name.lower() == "config.xml" or digest(dest) == digest(src):
                    continue
                replace(dest, backup / "old" / name)
            files[name] = dest.exists()
        if not files:
            backup.rmdir()
            return "Pliki są aktualne."
        (backup / "version.txt").write_text(version, "utf8")
        (backup / "files.json").write_text(json.dumps(files), "utf8")
        try:
            for name in files:
                replace(stage / name, root / name)
        except Exception:
            restore(root, backup)
            raise
    if target in ("PS Vita (VPK)", "3DS (CIA)"):
        return "Przygotowano " + TARGETS[target][3] + ". Zainstaluj pakiet na konsoli."
    return "Zaktualizowano " + target


def movies(root, target, lang, report):
    folder = {"PS Vita (VPK)": "data/reclaw/", "Switch": "switch/reclaw/",
              "3DS (CIA)": "3ds/reclaw/", "3DS (3DSX)": "3ds/reclaw/"}.get(target, "")
    manifest = HOME / "movies.json"
    if not manifest.exists():
        raise ValueError("Brak movies.json. Podaj własne źródła filmów według AKTUALIZACJE.md.")
    items = json.loads(manifest.read_text("utf8")).get(lang)
    if not items:
        raise ValueError("Brak źródeł dla tego języka.")
    count = 0
    for name, info in items.items():
        if not re.fullmatch(r"movie_0[0-9]\.(mpg|mp4|avi)", name):
            raise ValueError("Niepoprawna nazwa filmu")
        dest = safe(root, folder + "movies/" + lang + "/" + name)
        if dest.exists():
            if digest(dest) != info["sha256"]:
                raise ValueError(f"Inna wersja {name}. Zachowano plik.")
            continue
        replace(download(info["url"], info["sha256"], info["size"], report), dest)
        count += 1
    return f"Pobrano {count} filmów. Sprawdzono {len(items)}."

def offline(root, target, folder):
    name = TARGETS[target][1]
    sums = (folder / "SHA256SUMS.txt").read_text("utf-8-sig").splitlines()
    sha = next((line[:64] for line in sums if line[64:].strip() == name), None)
    if not sha or digest(folder / name) != sha:
        raise ValueError("Brak sumy lub niezgodna suma SHA-256.")
    return install(root, target, folder / name, True, folder.name)


def main():
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    app = tk.Tk()
    smoke = "--smoke-test" in sys.argv
    if smoke:
        app.withdraw()
    app.title("ReClaw   •   Aktualizacje i filmy")
    app.geometry("680x555")
    box = ttk.Frame(app, padding=18)
    box.pack(fill="both", expand=True)
    box.columnconfigure(0, weight=1)
    cfg = Path.home() / ".reclaw-update.json"
    settings = json.loads(cfg.read_text("utf8")) if cfg.exists() else {}
    target = tk.StringVar(value=settings.get("target", "Windows x64" if os.name == "nt" else "Linux x64"))
    channel = tk.StringVar(value="Pre-release")
    auto = tk.BooleanVar(value=settings.get("auto", True))
    lang = tk.StringVar(value=settings.get("lang", "pl"))
    path = tk.StringVar(value=settings.get("path", ""))
    status = tk.StringVar(value="Wybierz platformę i katalog.")
    events = queue.Queue()
    pending = None
    busy = False

    def save():
        cfg.write_text(json.dumps(dict(target=target.get(), channel=channel.get(),
                       auto=auto.get(), lang=lang.get(), path=path.get())), "utf8")

    def change(event=None):
        nonlocal pending
        pending = None
        notes.delete("1.0", "end")
        status.set("Sprawdź wydania lub wybierz paczkę lokalną.")
        if event and event.widget == platforms:
            path.set("")
        save()

    def browse():
        directory = filedialog.askdirectory()
        if directory:
            path.set(directory)
            save()

    def play():
        launch = {"win32": ("Windows x64", "ReClaw.exe"), "linux": ("Linux x64", "run.sh")}
        if sys.platform not in launch or launch[sys.platform][0] != target.get():
            status.set("Uruchom grę na wybranym urządzeniu.")
            return
        root = Path(path.get()).resolve()
        program = root / launch[sys.platform][1]
        if not path.get() or not program.is_file():
            status.set("Wybierz katalog gry.")
            return
        try:
            subprocess.Popen([str(program)], cwd=root)
        except OSError as error:
            status.set(str(error))
        else:
            app.destroy()

    def run(job):
        nonlocal busy
        if busy:
            return
        busy = True
        status.set("Sprawdzanie…")
        for control in box.winfo_children():
            if isinstance(control, (ttk.Button, ttk.Checkbutton, ttk.Combobox)):
                control.state(["disabled"])
        def worker():
            try:
                events.put(("done", job()))
            except Exception as error:
                events.put(("error", str(error)))
        threading.Thread(target=worker, daemon=True).start()

    def poll():
        nonlocal busy, pending
        while not events.empty():
            kind, value = events.get()
            if kind == "progress":
                status.set(value)
                continue
            busy = False
            for control in box.winfo_children():
                if isinstance(control, (ttk.Button, ttk.Checkbutton, ttk.Combobox)):
                    control.state(["!disabled"])
            if isinstance(value, tuple):
                pending, current = value
                notes.delete("1.0", "end")
                notes.insert("end", pending[0] + "\n" + pending[1])
                status.set(("Plik na karcie jest aktualny • " if current else "Wydanie ") +
                           pending[0] + " • " + str(pending[4] // 1024) + " KiB")
            else:
                status.set(value)
        app.after(100, poll)

    def check():
        change()
        platform, exp = target.get(), True
        directory = path.get()
        def find():
            release = latest(platform, exp)
            dest = TARGETS[platform][3]
            current = False
            if directory and "/" in dest and Path(directory).is_dir():
                file = safe(Path(directory).resolve(), dest)
                current = file.is_file() and digest(file) == release[3]
            return release, current
        run(find)

    def action(kind):
        platform, language = target.get(), lang.get()
        if not path.get() or not Path(path.get()).is_dir():
            messagebox.showwarning("ReClaw", "Wybierz istniejący katalog docelowy.")
            return
        root = Path(path.get()).resolve()
        if "/" not in TARGETS[platform][3] and not (root / TARGETS[platform][3]).is_file():
            messagebox.showwarning("ReClaw", "Wybierz katalog gry z plikiem " + TARGETS[platform][3])
            return
        if kind == "online" and pending is None:
            check()
            return
        if kind == "offline":
            directory = filedialog.askdirectory(title="Folder paczek z SHA256SUMS.txt", initialdir=HOME)
            if not directory:
                return
        warning = ""
        if kind == "online":
            warning = f"Wydanie {pending[0]} może zastąpić wersję multiplayer inną gałęzią.\n"
        elif kind == "offline":
            warning = "Używaj wyłącznie zaufanych paczek lokalnych.\n"
        if not messagebox.askokcancel("ReClaw", warning + f"Zamknij grę przed zmianami.\n{platform}\n{root}\nKontynuować?"):
            return
        def report(msg):
            events.put(("progress", msg))
        def task():
            if kind == "movies":
                return movies(root, platform, language, report)
            if kind == "offline":
                return offline(root, platform, Path(directory))
            if kind == "rollback":
                backups = sorted(p for p in history(root, platform).glob("*") if p.name.isdigit() and (p/"files.json").exists())
                if not backups:
                    return "Brak kopii do przywrócenia."
                restore(root, backups[-1])
                return "Cofnięto zmiany plików. VPK i CIA wymagają instalacji na urządzeniu."
            tag, _, url, sha, size = pending
            return install(root, platform, download(url, sha, size, report), False, tag)
        run(task)

    def combo(var, values, row, col):
        widget = ttk.Combobox(box, textvariable=var, values=values, state="readonly")
        widget.grid(row=row, column=col, sticky="ew", padx=4, pady=5)
        widget.bind("<<ComboboxSelected>>", change)
        return widget

    def button(title, command, row, col):
        ttk.Button(box, text=title, command=command).grid(row=row, column=col, sticky="ew", padx=4, pady=4)

    ttk.Label(box, text="ReClaw   /   Aktualizacje", font=("TkDefaultFont", 16, "bold")).grid(row=0, column=0, sticky="w")
    platforms = combo(target, [name for name in TARGETS if not name.startswith("macOS")], 1, 0)
    combo(channel, ["Pre-release"], 1, 1)
    ttk.Label(box, text="PC — katalog gry     •     Konsole — katalog główny karty SD lub ux0").grid(row=2, columnspan=2, sticky="w")
    ttk.Entry(box, textvariable=path, state="readonly").grid(row=3, column=0, sticky="ew", padx=4)
    button("Wybierz katalog", browse, 3, 1)
    ttk.Checkbutton(box, text="Sprawdzaj przy starcie aktualizatora", variable=auto, command=save).grid(row=4, column=0, sticky="w")
    button("Sprawdź wydania", check, 4, 1)
    notes = tk.Text(box, width=48, height=7, wrap="word")
    notes.grid(row=5, columnspan=2, sticky="nsew", padx=4, pady=6)
    box.rowconfigure(5, weight=1)
    button("Pobierz i zastosuj wydanie", lambda: action("online"), 6, 0)
    button("Cofnij zmianę", lambda: action("rollback"), 6, 1)
    button("Zastosuj lokalną paczkę", lambda: action("offline"), 7, 0)
    button("Graj na komputerze", play, 7, 1)
    combo(lang, ["pl", "en"], 8, 1)
    button("Sprawdź i pobierz brakujące filmy", lambda: action("movies"), 8, 0)
    ttk.Label(box, textvariable=status, wraplength=590).grid(row=9, columnspan=2, sticky="w", pady=6)
    def close():
        if not busy:
            app.destroy()
        else:
            status.set("Poczekaj na zakończenie operacji.")
    app.protocol("WM_DELETE_WINDOW", close)
    poll()
    if smoke:
        app.after(100, app.destroy)
    elif auto.get():
        check()
    app.mainloop()


if __name__ == "__main__":
    main()
