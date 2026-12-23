#!/usr/bin/env python3
"""Replays tests/treasure/*.txt in the normal game and compares the treasure
picked up with the "# expect treasure N of M" line of each script.

    scripts/routes/check_routes.py --game DIR [--exe openclaw] [--only l03] [--window]

--window: shows the game (else nothing is drawn on the screen)."""
import argparse, glob, os, re, subprocess, sys

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("--game", required=True); ap.add_argument("--exe", default="openclaw")
ap.add_argument("--only", default=""); ap.add_argument("--window", action="store_true")
a = ap.parse_args()
repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
bad = 0
for f in sorted(glob.glob(os.path.join(repo, "tests", "treasure", "*.txt"))):
    if a.only not in os.path.basename(f): continue
    env = dict(os.environ, RECLAW_FAST="1", RECLAW_WINDOW="320x180@0.25", RECLAW_PHYSICS="tiles5", RECLAW_AUTOPLAY=f)
    if not a.window: env.update(SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy")
    want = re.search(r"# expect treasure (\d+) of (\d+)", open(f).read())
    out = subprocess.run([os.path.join(os.path.abspath(a.game), a.exe)], cwd=a.game, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode(errors="replace")
    got = re.search(r"treasure summary: (\d+) of (\d+)", out)
    ok = bool(want and got and want.groups() == got.groups()); bad += not ok
    print("%-22s %s  treasure %s, expected %s" % (os.path.basename(f), "ok  " if ok else "FAIL", " of ".join(got.groups()) if got else "-", " of ".join(want.groups()) if want else "-"), flush=True)
sys.exit(1 if bad else 0)
