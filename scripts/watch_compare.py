#!/usr/bin/env python3
"""Compare the actors logged by Autoplay's `watch` in two runs of one test.

    scripts/watch_compare.py LOG_A LOG_B [--px 8]

Lines: "[autoplay] t=T [step=S] watch NAME#ID pos=X,Y vis=V alpha=A anim=ANIM[ dead|phased]".
Samples are lined up by step (or, in older logs, by time since the first
`> watch` command). For every kind of actor (NAME) it prints how far apart
the same actors are at most, when they first drift more than --px pixels,
and the samples where they are dead / alive or animate differently, so the
moves of enemies, crates, platforms and bosses can be checked per kind.
"""
import argparse
import re
import sys
from collections import defaultdict

WATCH = re.compile(r"\[autoplay\] t=(\d+)(?: step=(\d+))? watch (\S+)#(\d+) pos=([-\d.]+),([-\d.]+) vis=(-?\d+) alpha=(-?\d+) anim=(\S*)(.*)")
CMD = re.compile(r"\[autoplay\] t=(\d+) step=(\d+) > watch ")


def load(path):
    samples = {}
    t0 = None
    with open(path, errors="replace") as f:
        for line in f:
            m = CMD.search(line)
            if m and t0 is None:
                t0 = int(m.group(1))
                continue
            m = WATCH.search(line)
            if not m:
                continue
            t, step, name, aid, x, y, vis, alpha, anim, rest = m.groups()
            key = int(step) if step is not None else (int(t) - (t0 or 0))
            samples[(name, int(aid), key)] = (float(x), float(y), int(vis), anim, rest.strip())
    return samples


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--px", type=float, default=8.0)
    args = ap.parse_args()
    a, b = load(args.a), load(args.b)
    kinds = defaultdict(lambda: {"n": 0, "max": 0.0, "where": None, "first": None, "state": 0, "only_a": 0, "only_b": 0, "actors": set()})
    for key in sorted(set(a) | set(b), key=lambda k: (k[0], k[2], k[1])):
        name, aid, when = key
        k = kinds[name]
        k["actors"].add(aid)
        if key not in b:
            k["only_a"] += 1
            continue
        if key not in a:
            k["only_b"] += 1
            continue
        (xa, ya, va, ana, ra), (xb, yb, vb, anb, rb) = a[key], b[key]
        d = ((xa - xb) ** 2 + (ya - yb) ** 2) ** 0.5
        k["n"] += 1
        if d > k["max"]:
            k["max"], k["where"] = d, (aid, when, (xa, ya), (xb, yb))
        if d > args.px and k["first"] is None:
            k["first"] = (aid, when, round(d, 1))
        if va != vb or ana != anb or ra != rb:
            k["state"] += 1
    if not kinds:
        print("no watch lines")
        return 1
    for name in sorted(kinds):
        k = kinds[name]
        line = f"{name}: {len(k['actors'])} actors, {k['n']} samples, max apart {k['max']:.1f} px"
        if k["where"]:
            aid, when, pa, pb = k["where"]
            line += f" (#{aid} at {when}: {pa[0]:.0f},{pa[1]:.0f} vs {pb[0]:.0f},{pb[1]:.0f})"
        if k["first"]:
            line += f"; first > {args.px:g} px: #{k['first'][0]} at {k['first'][1]} ({k['first'][2]} px)"
        if k["state"]:
            line += f"; anim/state differs in {k['state']}"
        if k["only_a"] or k["only_b"]:
            line += f"; only in A {k['only_a']}, only in B {k['only_b']}"
        print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
