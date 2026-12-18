#!/usr/bin/env python3
"""Compares two survey logs (tests/survey, every actor of a level) actor by actor.

    scripts/physics_test.py --tests survey --game /tmp/rt --game2 /tmp/rt2 \\
        --modes box2d,tiles5@2 --logs /tmp/sv --only l08
    scripts/survey_compare.py /tmp/sv/l08.txt.box2d.log "/tmp/sv/l08.txt.tiles5@2.log" [PX]

Per kind (bosses, enemies, crates, platforms, other): how many moved and how many
moved over a different range (min/max x and y apart more than PX, default 4), and
the actors that stood still in a different place. Ranges, not paths: two runs of
the same level are out of step (enemies start their patrols at other moments).
"""
import collections, re, sys

def load(f):
    tr = collections.defaultdict(list)
    for l in open(f, errors="ignore"):
        m = re.search(r"step=(\d+) watch (\S+) pos=([-\d.]+),([-\d.]+).*?anim=(\S+)( dead| phased)?", l)
        if m:
            tr[m[2]].append((int(m[1]), float(m[3]), float(m[4]), m[5], m[6] or ""))
    return tr

def kind(n):
    l = n.lower()
    if any(k in l for k in ("crate", "keg", "statue", "vase", "barrel")): return "skrzynie"
    if any(k in l for k in ("laraux", "katherine", "wolvington", "gabriel", "marrow", "aquatis", "redtail", "omar")): return "bossowie"
    if any(k in l for k in ("officer", "soldier", "rat", "cutthroat", "robber", "merc", "siren", "fish", "seagull",
                            "pegleg", "crab", "bearsailor", "tigerguard", "chameleon", "monkey", "parrot", "guard",
                            "wolf", "hermit", "punk", "fox", "sailor", "pirate")): return "przeciwnicy"
    if any(k in l for k in ("elevator", "platform", "crumbl", "spring", "rope", "peg", "seesaw", "tog", "floor")): return "platformy"
    return "inne"

def main():
    A, B = load(sys.argv[1]), load(sys.argv[2])
    thr = float(sys.argv[3]) if len(sys.argv) > 3 else 4.0
    stats = collections.defaultdict(lambda: [0, 0, 0])
    bad = []
    rng = lambda t, i: (min(p[i] for p in t), max(p[i] for p in t))
    moved = lambda t: rng(t, 1)[1] - rng(t, 1)[0] + rng(t, 2)[1] - rng(t, 2)[0] > 0.5
    for n in sorted(set(A) | set(B)):
        a, b, c = A.get(n, []), B.get(n, []), kind(n)
        if not a or not b:
            if len(a) + len(b) > 2: bad.append((c, n, "only in %s" % ("A" if a else "B")))
            continue
        if not moved(a) and not moved(b):
            if abs(a[-1][1] - b[-1][1]) > thr or abs(a[-1][2] - b[-1][2]) > thr:
                stats[c][2] += 1
                bad.append((c, n, "stands at %.0f,%.0f vs %.0f,%.0f" % (a[-1][1], a[-1][2], b[-1][1], b[-1][2])))
            continue
        stats[c][0] += 1
        d = max(abs(rng(a, i)[j] - rng(b, i)[j]) for i in (1, 2) for j in (0, 1))
        if d > thr or a[-1][4] != b[-1][4]:
            stats[c][1] += 1
            bad.append((c, n, "x %.0f..%.0f / %.0f..%.0f  y %.0f..%.0f / %.0f..%.0f  (%.1f px)%s" % (
                rng(a, 1) + rng(b, 1) + rng(a, 2) + rng(b, 2) + (d,
                " state %s/%s" % (a[-1][4] or "-", b[-1][4] or "-") if a[-1][4] != b[-1][4] else ""))))
    for c, (m, x, s) in sorted(stats.items()):
        print("  %s: moving %d, different %d%s" % (c, m, x, ", standing elsewhere %d" % s if s else ""))
    for c, n, t in bad:
        print("   ! [%s] %s: %s" % (c, n, t))

if __name__ == "__main__":
    main()
