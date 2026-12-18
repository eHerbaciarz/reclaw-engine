#!/usr/bin/env python3
"""ReClaw autoplay test (tests/physics/*.txt) -> script for the original game's
RecLog.lua plugin (reclaw_script.txt).

    convert_autoplay.py TEST.txt RECLAW_LOG [WATCH ...] > reclaw_script.txt

Steps become ms (60 steps a second, from the first gameplay frame as the autoplay
origin), keys become CrazyHook inputs, "tpto" becomes "tp X Y" with the position
ReClaw printed for it (RECLAW_LOG: a log of the same test), "cmd" lines are
dropped (run the original with -GOD for invulnerable). WATCH: logic names of the
original to log every frame (default: BOSS).
"""
import re, sys

KEYS = {"Left": "Left", "Right": "Right", "Up": "Up", "Down": "Down", "Space": "Jump",
        "Left Ctrl": "Attack", "Left Alt": "Pistol", "Left Shift": "Lift", "Z": "Magic", "X": "Dynamite"}

def ms(step):
    return int(round(step * 1000 / 60))

def main():
    test, log = sys.argv[1], sys.argv[2]
    watch = sys.argv[3:] or ["BOSS"]
    tp = [tuple(map(float, m)) for m in re.findall(r"\[autoplay\] tpto \S+ -> ([-\d.]+),([-\d.]+)", open(log, errors="ignore").read())]
    out = ["0 watch %s" % w for w in watch]
    ntp = 0
    for line in open(test):
        line = line.split("#")[0].strip()
        m = re.match(r"@(\d+)\s+(\S+)\s*(.*)$", line)
        if not m:
            continue
        step, cmd, rest = int(m[1]), m[2], m[3].strip()
        if cmd in ("down", "up"):
            out.append("%d %s %s" % (ms(step), cmd, KEYS.get(rest, rest)))
        elif cmd == "tap":
            km = re.match(r"(.+?)\s+(\d+)$", rest)
            key, dur = (km[1], int(km[2])) if km else (rest, 80)
            out.append("%d tap %s %d" % (ms(step), KEYS.get(key, key), dur))
        elif cmd == "tpto" and ntp < len(tp):
            out.append("%d tp %d %d" % (ms(step), tp[ntp][0], tp[ntp][1])); ntp += 1
        elif cmd == "cmd" and rest.startswith("teleport "):
            x, y = rest.split()[1:3]
            out.append("%d tp %s %s" % (ms(step), x, y))
        elif cmd == "quit":
            out.append("%d quit" % ms(step))
    print("\n".join(out))

if __name__ == "__main__":
    main()
