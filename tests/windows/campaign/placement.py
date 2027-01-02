"""Smoke-test three campaign encounters on a staged Windows noBox build.

Run from a writable test directory with the path to the game directory.
Uses teleportation on a test copy. Does not play a complete level.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys


def run(game, label, level, script):
    route = Path(label + '.txt').resolve()
    log = Path(label + '.log').resolve()
    route.write_text(f'wait 2000\nlevel {level}\nwaitplay\nwait 160\n'
                     'cmd godhits\ncmd invulnerable\nlog 100\n' + script + '\nquit\n',
                     encoding='ascii')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
               RECLAW_AUTOPLAY=str(route), RECLAW_PHYSICS='tiles5', RECLAW_FAST='1',
               RECLAW_WINDOW='320x180@0.25', RECLAW_NO_SAVES='1', RECLAW_NO_SOUNDS='1')
    env.pop('RECLAW_SEED', None)
    with log.open('wb') as stream:
        subprocess.run([game / 'openclaw.exe'], cwd=game, env=env, stdout=stream,
                       stderr=subprocess.STDOUT, timeout=100, check=True,
                       creationflags=subprocess.CREATE_NO_WINDOW)
    text = log.read_text(errors='replace')
    if 'Failed to get raycast result down' in text or '> quit' not in text:
        raise RuntimeError(f'Check {log}')
    return text


def check(game, level, actor, x, y):
    label = f'placement-{level}'
    listing = run(game, label + '-list', level, f'list {actor}\nwait 50')
    matches = [uid for uid, px, py in re.findall(
        rf'list {actor}#(\d+) pos=([\d.]+),([\d.]+)', listing)
        if abs(float(px) - x) <= 2 and abs(float(py) - y) <= 2]
    if len(matches) != 1:
        raise RuntimeError(f'Expected one {actor} at {x},{y}')
    uid = matches[0]
    target = f'tpto {actor} {uid}'
    if level == 8:
        script = 'watch Gabriel 50 2000\ntap Right 40\nwait 300\n'
        for dx, dy, delay in [(-50, -103, 130), (-65, -101, 90), (-55, -125, 150),
                              (-35, -60, 60), (-70, -50, 60), (-90, -105, 120)]:
            script += f'{target} {dx} {dy}\nwait {delay}\ntap Left Ctrl 220\nwait 720\n'
        text = run(game, label, level, script + 'wait 500')
        return bool(re.search(r'watch Level8_GabrielCannon#.* anim=rise ', text)
                    and 'GABRIELCANNON/BUTTON1.WAV' in text.upper())
    move = '280 -60\nwait 6500' if level == 3 else '-280 -62\nwait 4400'
    text = run(game, label, level, f'watch {actor} 250 500\n{target} {move}')
    samples = [(float(px), float(py)) for px, py in re.findall(
        rf'watch {actor}#{uid} pos=([\d.]+),([\d.]+)', text)]
    return (len(samples) >= 10 and all(abs(py - y) <= 2 for _, py in samples)
            and (level != 5 or any(abs(px - x) > 16 for px, _ in samples)))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('game', type=Path)
    game = parser.parse_args().game.resolve()
    failed = False
    for case in [(3, 'Level3_RobberThief', 19892, 3853),
                 (5, 'Level5_TownGuard1', 22023, 4535),
                 (8, 'Level8_GabrielButton', 42961, 4779)]:
        passed = check(game, *case)
        print(f'Level {case[0]}:', 'PASS' if passed else 'FAIL', flush=True)
        failed |= not passed
    sys.exit(int(failed))
