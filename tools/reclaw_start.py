"""Startup launcher: check only before starting the game; apply updates while it is closed."""
import argparse
import os
import platform
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import zipfile

import reclaw_update as updater


def build_epoch(root):
    marker = root / ('Contents/Resources/reclaw-build-epoch.txt' if root.suffix == '.app' else 'reclaw-build-epoch.txt')
    try:
        return int(marker.read_text('ascii').strip())
    except (OSError, ValueError):
        return 0


def install_mac(root, archive):
    # ditto preserves executable permissions and the bundle signature. Validate
    # the archive before extraction; only replace a complete, verified bundle.
    backup = root.with_name(root.name + '.bak-' + str(time.time_ns()))
    with tempfile.TemporaryDirectory(dir=root.parent) as tmp:
        stage = Path(tmp)
        with zipfile.ZipFile(archive) as z:
            total = 0
            for item in z.infolist():
                name = item.filename.rstrip('/')
                updater.safe(stage.resolve(), name)
                total += item.file_size
                if total > updater.LIMIT:
                    raise ValueError('Archive too large')
                if (item.external_attr >> 16) & 0o170000 == 0o120000:
                    raise ValueError('Unexpected symbolic link in app archive')
        subprocess.run(['/usr/bin/ditto', '-x', '-k', str(archive), str(stage)], check=True)
        new = stage/'ReClaw.app'
        subprocess.run(['/usr/bin/codesign', '--verify', '--deep', '--strict', str(new)], check=True)
        root.rename(backup)
        try:
            new.rename(root)
        except OSError:
            backup.rename(root)
            raise


def check(root, target, ask, report, failed, handoff=None):
    epoch = build_epoch(root)
    if epoch <= 0:
        return
    try:
        tag, _, url, sha, size = updater.latest(target, True, epoch)
    except Exception:
        return
    if not ask(tag, sha):
        return
    if handoff is not None:
        handoff(tag, sha)
        return True
    try:
        package = updater.download(url, sha, size, report)
        if root.suffix == '.app':
            install_mac(root, package)
        else:
            updater.install(root, target, package, False, tag)
    except Exception as error:
        failed(str(error))


def wait_parent(pid):
    if os.name == 'nt':
        import ctypes
        k = ctypes.windll.kernel32
        k.OpenProcess.restype = ctypes.c_void_p
        k.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
        k.CloseHandle.argtypes = [ctypes.c_void_p]
        handle = k.OpenProcess(0x00100000, False, pid)
        if handle:
            k.WaitForSingleObject(handle, 15000)
            k.CloseHandle(handle)
    else:
        for _ in range(150):
            try:
                os.kill(pid, 0)
            except ProcessLookupError:
                break
            time.sleep(.1)


def dialogs():
    if os.name == 'nt':
        import ctypes
        box = ctypes.windll.user32.MessageBoxW
        return (lambda tag, sha: box(None, f'New pre-release {tag} is available. Install it now?', 'ReClaw', 0x124) == 6,
                lambda msg: box(None, msg, 'ReClaw update failed', 0x10), lambda: None)
    if sys.platform == 'darwin':
        def ask(tag, sha):
            script = 'on run argv\ndisplay dialog (item 1 of argv) buttons {"Skip", "Install"} default button "Skip" cancel button "Skip" with title "ReClaw"\nend run'
            return subprocess.run(['/usr/bin/osascript', '-e', script, f'New pre-release {tag} is available. Install it now?'], capture_output=True).returncode == 0
        def failed(msg):
            subprocess.run(['/usr/bin/osascript', '-e', 'on run argv\ndisplay alert (item 1 of argv) as warning\nend run', msg], capture_output=True)
        return ask, failed, lambda: None
    try:
        import tkinter as tk
        from tkinter import messagebox
        window = tk.Tk()
        window.withdraw()
        return (lambda tag, sha: messagebox.askyesno('ReClaw', f'New pre-release {tag} is available. Install it now?'),
                lambda msg: messagebox.showerror('ReClaw', msg), window.destroy)
    except Exception:
        if shutil.which('zenity'):
            return (lambda tag, sha: subprocess.run(['zenity', '--question', '--title=ReClaw', f'--text=New pre-release {tag} is available. Install it now?']).returncode == 0,
                    lambda msg: subprocess.run(['zenity', '--error', f'--text={msg}']), lambda: None)
        raise


def startup_updates_enabled():
    base = Path(__file__).resolve().parent
    if not getattr(sys, 'frozen', False):
        base = base.parent / 'platform'
    try:
        return (base / 'startup-updates.txt').read_text('ascii').strip() == '1'
    except OSError:
        return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--root', type=Path)
    parser.add_argument('--parent', type=int)
    parser.add_argument('--approved-tag')
    parser.add_argument('--approved-sha')
    args, game_args = parser.parse_known_args()
    if game_args[:1] == ['--']:
        game_args = game_args[1:]
    source = Path(sys.executable if getattr(sys, 'frozen', False) else __file__).resolve()
    default_root = source.parents[2] if sys.platform == "darwin" and source.parent.name == "MacOS" and source.parents[2].suffix == ".app" else source.parent
    root = (args.root or default_root).resolve()
    def handoff(tag, sha):
        # Only make a temporary copy when the user confirms an update. The
        # running launcher and engine can then both be replaced safely.
        tmp = Path(tempfile.mkdtemp(prefix='reclaw-start-'))
        child = tmp / source.name
        shutil.copy2(source, child)
        env = os.environ.copy()
        env['PYINSTALLER_RESET_ENVIRONMENT'] = '1'
        subprocess.Popen([str(child), '--root', str(root), '--parent', str(os.getpid()),
                          '--approved-tag', tag, '--approved-sha', sha, '--', *game_args], env=env)

    if args.parent is not None:
        wait_parent(args.parent)
    target = 'Windows x64' if os.name == 'nt' else ('macOS ARM64' if platform.machine() == 'arm64' else 'macOS x64') if sys.platform == 'darwin' else 'Linux x64'
    executable = root / ('openclaw.exe' if os.name == 'nt' else 'Contents/MacOS/openclaw' if sys.platform == 'darwin' else 'openclaw')
    if startup_updates_enabled():
        try:
            ask, failed, close = dialogs()
            if args.approved_tag:
                # Recheck the selected release and verify the exact approved asset.
                def approved(tag, sha):
                    return tag == args.approved_tag and sha == args.approved_sha
                deferred = check(root, target, approved, lambda msg: None, failed)
            else:
                deferred = check(root, target, ask, lambda msg: None, failed, handoff if getattr(sys, 'frozen', False) else None)
            close()
            if deferred:
                return
        except Exception:
            pass
    env = os.environ.copy()
    env['PYINSTALLER_RESET_ENVIRONMENT'] = '1'
    if sys.platform.startswith('linux'):
        env['LD_LIBRARY_PATH'] = str(root/'lib') + ':' + env.get('LD_LIBRARY_PATH_ORIG', '')
    if os.name == 'nt' and getattr(sys, 'frozen', False):
        import ctypes
        ctypes.windll.kernel32.SetDllDirectoryW(None)
    subprocess.Popen([str(executable), *game_args], cwd=root if root.suffix != '.app' else root.parent, env=env)
    if args.parent is not None and os.name != 'nt' and getattr(sys, 'frozen', False):
        source.unlink(missing_ok=True)
        source.parent.rmdir()


if __name__ == '__main__':
    main()
