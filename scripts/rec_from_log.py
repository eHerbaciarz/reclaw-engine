#!/usr/bin/env python3
"""Recordings from a log (PS2: PCSX2's emulog.txt, or reclaw.log).

With <RecordInput>1</RecordInput> in config.xml the game writes every
recorded line to the log as "[rec] ...". This puts each recording into its
own file, ready for the tester (scripts/physics_test.py --replay FILE):

    python3 rec_from_log.py emulog.txt [out_folder]

Output: rec_from_log_1.txt, rec_from_log_2.txt ... (one per level played).
"""
import os
import sys


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "."
    os.makedirs(out, exist_ok=True)
    recs, cur = [], None
    with open(src, encoding="utf-8", errors="replace") as f:
        for line in f:
            i = line.find("[rec] ")
            if i < 0:
                continue
            text = line[i + 6:].rstrip("\r\n")
            if text.startswith("# ReClaw input recording"):
                cur = []
                recs.append(cur)
            if text.startswith("saved "):
                continue
            if cur is not None:
                cur.append(text)
    for n, lines in enumerate(recs, 1):
        path = os.path.join(out, "rec_from_log_%d.txt" % n)
        with open(path, "w", encoding="utf-8") as f:
            f.write("\n".join(lines) + "\n")
        level = next((l for l in lines if l.startswith("level ")), "level ?")
        steps = next((l.split()[0][1:] for l in reversed(lines) if l.endswith(" end")), "?")
        print("%s: %s, %s steps (%d lines)" % (path, level, steps, len(lines)))
    if not recs:
        print("no [rec] lines in", src)
    return 0


if __name__ == "__main__":
    sys.exit(main())
