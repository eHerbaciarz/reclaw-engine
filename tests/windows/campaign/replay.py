"""Run one recorded noBox route in a staged Windows test build."""
import argparse
import os
from pathlib import Path
import re
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument("game", type=Path, help="directory with ReClaw.exe, updated ASSETS.ZIP and CLAW.REZ")
parser.add_argument("level", type=int, choices=range(8, 15))
args = parser.parse_args()
game = args.game.resolve()
route = Path(__file__).resolve().parent / "routes" / f"l{args.level}_win.txt"
env = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy",
           RECLAW_AUTOPLAY=str(route), RECLAW_PHYSICS="tiles5", RECLAW_FAST="1",
           RECLAW_WINDOW="320x180@0.25", RECLAW_NO_SAVES="1", RECLAW_NO_SOUNDS="1")
env.pop("RECLAW_SEED", None)
log = Path(f"replay-{args.level}.log").resolve()
with log.open("wb") as stream:
    run = subprocess.run([str(game / "ReClaw.exe")], cwd=game, env=env,
                         stdout=stream, stderr=subprocess.STDOUT, timeout=600)
out = log.read_text(errors="replace")
hp = [int(x) for x in re.findall(r"log pos=.*? hp=(-?\d+) anim=", out)]
ok = (run.returncode == 0 and hp and min(hp) > 0 and
      "states/booty" in out.lower() and "mappiece.wav" in out.lower())
print("PASS" if ok else "FAIL", "min HP", min(hp, default=None), log)
raise SystemExit(0 if ok else 1)
