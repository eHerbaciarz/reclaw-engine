#!/usr/bin/env python3
"""Physics tester for the desktop (Linux) build.

Runs every tests/physics/*.txt autoplay script with Box2D and with the tiles
physics (RECLAW_PHYSICS), headless, and compares Claw's path:

    scripts/physics_test.py --game /tmp/rt [--only 02] [--modes box2d,tiles]

--game: folder with openclaw, data/en/CLAW.REZ, ASSETS.ZIP ... (a Linux
package or scripts/stage_bundle.sh + make_reclaw_tree.sh output).
Also replays recordings: --replay save/rec_L2_1.txt (keys MK pressed, with
<RecordInput>1</RecordInput>) and prints how far Claw ends up from where he
was in the recording.
"""
import argparse, glob, os, re, subprocess, sys

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LOG_RE = re.compile(r"\[autoplay\] t=(\d+) log pos=([-\d.]+),([-\d.]+) vel=([-\d.]+),([-\d.]+) st=(-?\d+) air=(-?\d+) climb=(-?\d+) ground=(-?\d+) hp=(-?\d+) anim=(\S+)(?: score=(-?\d+))?")


GAME2 = ""


def run(game, script, mode, timeout, extra_env=None):
    # mode: box2d, tiles, or tiles with stages off: tiles-s0 (no sensor actors), tiles-a0 (no attached sensors)
    # MODE@2: the same mode with the game in --game2 (e.g. a build without Box2D)
    if "@2" in mode:
        game, mode = GAME2, mode.replace("@2", "")
    base = mode.split("-")[0]
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
               RECLAW_AUTOPLAY=os.path.abspath(script), RECLAW_PHYSICS=base, RECLAW_FAST="1")
    if "-s0" in mode:
        env["RECLAW_TILE_SENSORS"] = "0"
    if "-a0" in mode:
        env["RECLAW_TILE_ATTACHED"] = "0"
    env.update(extra_env or {})
    try:
        p = subprocess.run(["./openclaw"], cwd=game, env=env, capture_output=True, text=True,
                           errors="replace", timeout=timeout)
        out, rc = p.stdout + p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out, rc = (e.stdout or b"").decode(errors="replace") + (e.stderr or b"").decode(errors="replace"), "timeout"
    samples = [m.groups() for m in LOG_RE.finditer(out)]
    return out, rc, samples


def compare(a, b):
    n = min(len(a), len(b))
    worst, worst_i, state_diff = 0.0, -1, 0
    for i in range(n):
        dx = float(a[i][1]) - float(b[i][1])
        dy = float(a[i][2]) - float(b[i][2])
        d = (dx * dx + dy * dy) ** 0.5
        if d > worst:
            worst, worst_i = d, i
        if a[i][5] != b[i][5] or a[i][8] != b[i][8]:
            state_diff += 1
    return n, worst, worst_i, state_diff


def problems(out):
    bad = []
    for line in out.splitlines():
        if ("Assertion" in line or "Segmentation" in line or "terminate called" in line
                or "[autoplay] ?" in line):
            bad.append(line.strip())
    return bad[:5]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game", default="/tmp/rt")
    ap.add_argument("--game2", default="", help="second game folder for modes written MODE@2")
    ap.add_argument("--only", default="")
    ap.add_argument("--modes", default="box2d,tiles")
    ap.add_argument("--timeout", type=int, default=240)
    ap.add_argument("--replay", default="")
    ap.add_argument("--logs", default="/tmp/physics_logs")
    ap.add_argument("--tests", default="physics", help="folder under tests/ (survey: every actor of each level)")
    a = ap.parse_args()
    global GAME2
    GAME2 = a.game2
    os.makedirs(a.logs, exist_ok=True)
    modes = a.modes.split(",")

    if a.replay:
        for mode in modes:
            out, rc, _ = run(a.game, a.replay, mode, a.timeout)
            open(os.path.join(a.logs, "replay_%s.log" % mode), "w").write(out)
            summ = [l for l in out.splitlines() if "[autoplay] summary" in l]
            print("%-6s rc=%s %s" % (mode, rc, summ[-1].split("summary: ")[1] if summ else "(no summary)"))
        return

    scripts = sorted(glob.glob(os.path.join(REPO, "tests", a.tests, "*.txt")))
    fails = 0
    for script in scripts:
        name = os.path.basename(script)
        if a.only and a.only not in name:
            continue
        if name.startswith("06_record"):
            # record with the keys pushed through SDL, then replay the recording
            for f in glob.glob(os.path.join(a.game, "save", "rec_*.txt")):
                os.remove(f)
            out, rc, _ = run(a.game, script, modes[0], a.timeout, {"RECLAW_RECORD": "1"})
            recs = sorted(glob.glob(os.path.join(a.game, "save", "rec_*.txt")))
            if not recs:
                print("%-22s FAIL: no recording written (rc=%s)" % (name, rc)); fails += 1
                continue
            out2, rc2, _ = run(a.game, recs[0], modes[0], a.timeout)
            open(os.path.join(a.logs, name + ".replay.log"), "w").write(out2)
            summ = [l for l in out2.splitlines() if "[autoplay] summary" in l]
            m = re.search(r"max off ([\d.]+) px", summ[-1]) if summ else None
            ok = bool(m) and float(m.group(1)) < 2.0
            print("%-22s %s  %s" % (name, "ok  " if ok else "FAIL", summ[-1].split("summary: ")[1] if summ else "(no summary)"))
            fails += 0 if ok else 1
            continue
        res = {}
        for mode in modes:
            out, rc, samples = run(a.game, script, mode, a.timeout)
            open(os.path.join(a.logs, "%s.%s.log" % (name, mode)), "w").write(out)
            res[mode] = (out, rc, samples)
        line = "%-22s" % name
        for mode in modes:
            out, rc, samples = res[mode]
            last = samples[-1] if samples else None
            line += "  %s: rc=%s n=%d end=%s hp=%s score=%s" % (mode, rc, len(samples),
                    ("%s,%s" % (last[1], last[2])) if last else "-", last[9] if last else "-",
                    last[11] if last else "-")
            for p in problems(out):
                line += "\n      ! " + p
        if len(modes) == 2:
            n, worst, wi, sd = compare(res[modes[0]][2], res[modes[1]][2])
            line += "\n      paths: %d samples, max apart %.1f px (sample %d, t=%s), state differs in %d" % (
                n, worst, wi, res[modes[0]][2][wi][0] if wi >= 0 else "-", sd)
        print(line)
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
