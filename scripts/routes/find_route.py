#!/usr/bin/env python3
"""Finds the keys that take Claw through a level and pick up its treasure, in
the running game itself, and writes them as a script for tests/routes.

    cmake -S platform/linux -B build-search -DRECLAW_ROUTE_SEARCH=ON && cmake --build build-search
    scripts/routes/find_route.py --game DIR --exe openclaw --level 2 --out tests/routes/l02_treasure.txt

The game (RouteSearch.cpp) is a tree of processes: each is one state of the
game, a move is a copy of it that plays some keys. levelmap.py says which
treasure is next and which moves look good; the game says what really happened.
Progress is saved after each treasure (OUT.state), --resume goes on from there.
"""
import argparse, heapq, itertools, json, os, socket, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
import numpy as np
from levelmap import LevelMap, RunField, INF, RISE, K

INVULNERABLE = 1500     # steps between the "invulnerable" cheats (they last 30 s)
SPOT = 5 * 10 ** 7       # (a place to stand on, from --next: @X/Y)
NIP = 10 ** 7            # catnip: its number + this
KEY = {-1: "Left", 1: "Right"}


class Node:
    __slots__ = "id step x y vx vy air climb ground st hp score picked new path held parent events cheat moves run left gone end hits loot drops nips cat hops lifts move".split()

    def mode(self): return 1 if self.climb else 0 if self.ground else 2


class Search:
    def __init__(self, a):
        self.a = a; self.dir = a.work; os.makedirs(self.dir, exist_ok=True)
        self.ids = itertools.count(1); self.pool, self.pool2 = ThreadPoolExecutor(a.jobs), ThreadPoolExecutor(a.jobs); self.runs = 0
        self.t0 = time.time(); self.finishing = False; self.before = frozenset(); self.carriers = (); self.nips = ()

    # --- the game -------------------------------------------------------
    def start(self, lines=(), step=40):
        for f in os.listdir(self.dir):
            if f.isdigit(): os.remove(os.path.join(self.dir, f))
        script = os.path.join(self.dir, "start.txt")
        with open(script, "w") as f:
            f.write("wait 2000\nlevel %d\nwaitplay\n@1 steprand\n@20 cmd godhits\n" % self.a.level)
            f.writelines(l + "\n" for l in lines)
            f.write("@%d serve %s\n" % (step, self.dir))
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", LP_NUM_THREADS="0", GALLIUM_DRIVER="softpipe", mesa_glthread="false", SDL_AUDIODRIVER="dummy", RECLAW_FAST="2",
                   RECLAW_WINDOW="320x180@0.25", RECLAW_PHYSICS="tiles5", RECLAW_AUTOPLAY=script)
        old = os.path.join(self.dir, "group")            # copies left by a run that was cut short
        if os.path.exists(old):
            try: os.killpg(int(open(old).read()), 9)
            except (OSError, ValueError): pass
        self.log = open(os.path.join(self.dir, "game.log"), "w")
        self.game = subprocess.Popen(["./" + self.a.exe], cwd=self.a.game, env=env, stdout=self.log, stderr=self.log, start_new_session=True)
        open(old, "w").write(str(self.game.pid))
        while not os.path.exists(os.path.join(self.dir, "0")):
            if self.game.poll() is not None: sys.exit("the game ended: see " + self.log.name)
            time.sleep(.2)
        time.sleep(.2)
        self.ask("0", "dump " + os.path.join(self.dir, "dump.txt"))
        n = self.parse(self.ask("0", "state"), None, [])
        n.id = "0"; n.held = frozenset(); n.cheat = -10 ** 6
        return n

    def ask(self, node, msg):
        s = socket.socket(socket.AF_UNIX); s.settimeout(120)
        s.connect(os.path.join(self.dir, str(node))); s.sendall((msg + "\n").encode())
        r = b""
        while True:
            b = s.recv(65536)
            if not b: break
            r += b
        s.close()
        return r.decode()

    def parse(self, r, parent, events):
        L = r.split("\n")
        if not L[0]: return None                         # (it crashed or hung)
        why, *kv = L[0].split()
        if why in ("fork", "bad"): return None
        v = dict(k.split("=") for k in kv)
        if why == "dead" and v["st"] != "-1": return None
        n = Node(); n.end = why == "dead"                # (no Claw any more: the level is over)
        n.step = int(v["step"]); n.x, n.y, n.vx, n.vy = (float(v[k]) for k in ("x", "y", "vx", "vy"))
        n.air, n.climb, n.ground, n.st, n.hp, n.score = (int(v[k]) for k in ("air", "climb", "ground", "st", "hp", "score"))
        n.picked = frozenset(map(int, L[1].split()[1:])) | self.before
        n.new = {int(i): (float(x), float(y)) for i, x, y in (t.split(":") for t in L[2].split()[1:])}
        n.gone = frozenset(map(int, L[4].split()[1:]))
        spots = lambda l: {int(i): (float(x), float(y)) for i, x, y in (t.split(":") for t in l.split()[1:])}
        n.lifts = spots(L[8]) if len(L) > 8 and L[8].startswith("lifts") else {}
        n.nips, n.cat = spots(L[7]), int(v["cat"]) * 60 // 1000                # (steps of catnip left)
        n.picked |= {NIP + i for i in self.nips if i not in n.nips}
        n.loot, n.drops = spots(L[5]), spots(L[6])       # crates and enemies with treasure in them; treasure that fell out
        n.picked |= {-i for i in self.carriers if i not in n.loot} if not n.end else {t for t in parent.picked if t < 0}     # (-ID: opened)
        n.path = [tuple(map(float, t.split(":"))) for t in L[3].split()[1:]]
        n.parent = parent; n.events = events; n.run = int(v["run"]) * 60 / 1000; n.left = 0; n.hits = 0
        return n

    def run(self, node, m):
        """plays move m from node: the new node, or None if Claw died"""
        ev, held = [], set(node.held)
        cheat = node.cheat
        if node.step - cheat > INVULNERABLE and node.cat <= 0:      # (it would end the catnip)
            ev.append((0, "!invulnerable")); cheat = node.step
        def want(t, keys, held):
            for k in sorted(held - keys): ev.append((t, "-" + k))
            for k in sorted(keys - held): ev.append((t, "+" + k))
            return set(keys)
        d = lambda v: {KEY[v]} if v else set()
        u = {-1: {"Up"}, 1: {"Down"}, 0: set()}[m["up"]]
        c = {"Left Ctrl"} if m.get("hit") else set()
        # On a ladder the game takes a jump only once Up / Down is let go, and a new
        # press only after the last one: Space goes down two steps later then.
        j0 = max(m.get("lead", 0), m.get("wait", 0), 2 if m["jump"] and (node.climb or held & {"Space", "Up", "Down"}) else 0)
        marks = {0}
        if m["t1"] < m["steps"]: marks.add(m["t1"])
        if m.get("t2", 9999) < m["steps"]: marks.add(m["t2"])
        if m["jump"]: marks |= {j0, j0 + m["jump"]} | ({j0 + 12} if node.climb and m["up"] else set())
        hit = m.get("at", 0)                             # (when the blow comes: in a jump it is later)
        wait = m.get("wait", 0)                          # (stands still first)
        if wait: marks.add(wait)
        blows = [hit + 30 * j for j in range(m.get("blows", 1))]
        if c: marks |= {a + b for a in blows for b in (0, 5)}
        for t in sorted(marks):
            if t < wait: held = want(t, set(), held); continue
            keys = d(m["d1"] if t < m["t1"] else m["d2"] if t < m.get("t2", 9999) else 0) | (c if any(a <= t < a + 5 for a in blows) else set())
            if not (node.climb and m["jump"] and t < j0 + 12): keys |= u
            if m["jump"] and j0 <= t < j0 + m["jump"]: keys.add("Space")
            held = want(t, keys, held)
        i = str(next(self.ids)); self.runs += 1
        n = self.parse(self.ask(node.id, "run %s %d %s %s" % (i, m["steps"], m["stop"], ";".join("%d%s" % e for e in ev))), node, ev)
        if n is None: return None
        n.move = m; n.id = i; n.cheat = cheat if n.cat <= 0 else -10 ** 6       # (the catnip ended it)
        ran = n.step - node.step                       # (stopped early: some keys were not reached)
        n.events = [e for e in ev if e[0] < ran]
        h = set(node.held)
        for _, k in n.events:
            if k[0] == "+": h.add(k[1:])
            elif k[0] == "-": h.discard(k[1:])
        n.held = frozenset(h)
        return n

    def after_warp(self, n):
        """he hangs there until the picture is back"""
        for _ in range(12):
            q = self.run(n, dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=60, stop="g", hit=0))
            self.kill(n)
            if q is None or q.end: return None
            n = q
            if n.ground or abs(n.y - n.parent.y) > 1: return n
        return None

    def kill(self, node):
        try: self.ask(node.id, "die")
        except OSError: pass

    def survey(self, root):
        """where the path lifts go (things far from Claw stand still: he is put beside each one)"""
        file = self.a.out + ".moving"
        if os.path.exists(file): return {int(k): v for k, v in json.load(open(file)).items()}
        out = {}
        for i, (x, y, name) in LevelMap(os.path.join(self.dir, "dump.txt")).actors.items():
            if "PathElevator" not in name: continue
            node, pts = root.id, []
            for k in range(90):
                new = str(next(self.ids)); t = ";".join("%d!teleport %d %d" % (s, x + 150, y - 150) for s in range(0, 12, 3))
                r = self.ask(node, "run %s 12 n %s" % (new, t))
                if node != root.id: self.ask(node, "die")
                node = new
                if r.startswith("dead"): break
                f = os.path.join(self.dir, "moving.txt"); self.ask(node, "dump " + f)
                for l in open(f):
                    if l.startswith("actor %d " % i): a = l.split(); pts.append((float(a[2]), float(a[3])))
            if node != root.id and not r.startswith("dead"): self.ask(node, "die")
            out[i] = pts                                 # (every 12 steps)
            print("survey: %s at %d,%d goes %d..%d, %d..%d" % (name, x, y, min(p[0] for p in pts or [(0, 0)]), max(p[0] for p in pts or [(0, 0)]), min(p[1] for p in pts or [(0, 0)]), max(p[1] for p in pts or [(0, 0)])), flush=True)
        json.dump(out, open(file, "w"))
        return out

    # --- moves ----------------------------------------------------------
    @staticmethod
    def moves(n):
        def m(d1=0, t1=999, d2=0, jump=0, up=0, steps=60, stop="n", hit=0):
            return dict(d1=d1, t1=t1, d2=d2, jump=jump, up=up, steps=steps, stop=stop, hit=hit)
        out = []
        if n.st == 15:                                  # on a rope
            for w in (0, 10, 20, 35, 50, 70, 90, 115, 140):
                if w: out.append(m(steps=w))
            for d in (-1, 1):
                for t1, up in ((999, 0), (999, -1), (12, 0), (12, -1)): out.append(m(d, t1, 0, jump=24, up=up, steps=140, stop="gc"))
            out.append(m(jump=24, up=-1, steps=140, stop="gc"))
            return out
        if n.climb:
            for u in (-1, 1):
                for s in (6, 15, 40): out.append(m(up=u, steps=s, stop="g"))
                out.append(m(up=u, steps=200, stop="g"))
            for d in (-1, 1):
                for t1, d2 in ((999, 0), (8, 0), (16, 0), (25, 0), (20, -d)): out.append(m(d, t1, d2, jump=24, steps=140, stop="gc"))
                out.append(m(d, 999, 0, jump=24, up=-1, steps=140, stop="gc"))
                out.append(m(d, 10, 0, jump=6, steps=140, stop="gc"))
            out.append(m(steps=20))
            return out
        if not n.ground:
            if n.vy < -7:                                # thrown up by a spring: turn aside at any height
                for d in (-1, 1):
                    for t1 in (0, 8, 16, 24, 32): out += [m(0, t1, d, steps=220, stop="gc"), m(0, t1, d, up=-1, steps=220, stop="gc")]
                    for t1 in (10, 20, 30): out.append(m(d, t1, 0, steps=220, stop="gc"))
                    for t1 in (14, 19, 24, 30): out.append(dict(m(d, t1, -d, steps=220, stop="gc"), t2=2 * t1))      # there and back
                out.append(m(steps=220, stop="gc")); out.append(m(up=-1, steps=220, stop="gc"))
                return out
            for d in (-1, 0, 1):
                out.append(m(d, steps=120, stop="gc")); out.append(m(d, steps=8, stop="g")); out.append(m(d, 12, 0, steps=120, stop="gc"))
                out.append(m(d, up=-1, steps=120, stop="gc"))
            return out
        for d in (-1, 1):
            for s in (3, 8, 18, 40, 90): out.append(m(d, steps=s))
            for j in (24, 12, 5):
                for t1, d2 in ((999, 0), (30, 0), (20, 0), (10, 0), (4, 0), (24, -d)):
                    if j == 24 or t1 in (999, 20): out.append(m(d, t1, d2, jump=j, steps=140, stop="gc"))
            out.append(m(d, 999, 0, jump=24, up=-1, steps=140, stop="gc"))
            out.append(m(d, 12, 0, jump=24, up=-1, steps=140, stop="gc"))
        out.append(m(jump=24, steps=140, stop="gc")); out.append(m(jump=24, up=-1, steps=140, stop="gc"))
        for u in (-1, 1):
            for s in (12, 40): out.append(m(up=u, steps=s))
        for s in (30, 60): out.append(m(steps=s))
        return out

    def is_timed(self, n):
        cx, cy = self.map.cell(n.x, n.y)
        return 0 <= cy < self.map.H and 0 <= cx < self.map.W and bool(self.map.timed[cy, cx])

    def on_lift(self, n):
        """standing on something that moves"""
        cx, cy = self.map.cell(n.x, n.y)
        if not n.ground or not (0 <= cy < self.map.H and 0 <= cx < self.map.W): return False
        if self.map.firm[max(cy - 1, 0):cy + 2, cx].any() and not self.map.toggle[cy, cx]: return False
        v = int(self.map.fl[cy, cx]); return not v & 6 or bool(v & 32) or bool(self.map.toggle[cy, cx])

    @staticmethod
    def falling(n): return 0 if n.vy < 4 else min(RISE + 15, RISE - 1 + max(1, int(n.vy * n.vy / 1.24 / 16)))

    def cost_at(self, f, n):
        """cost from a node to the field's target, in steps"""
        cx, cy = self.map.cell(n.x, n.y); best = INF
        k = 0 if n.ground or n.climb or n.vy >= 0 else 6 if n.vy > -7 or isinstance(f, RunField) else 22
        if n.vy > 0 and not (n.ground or n.climb or isinstance(f, RunField)): k = self.falling(n)
        if self.on_lift(n): k = 8                        # (no waiting for it any more)
        for a in (-1, 0, 1):
            for b in (-1, 0, 1):
                if 0 <= cx + a < self.map.W and 0 <= cy + b < self.map.H:
                    best = min(best, (f.at(cx + a, cy + b, k, n.run) if isinstance(f, RunField) else int(f[cy + b, cx + a, k])) + 40 * (abs(a) + abs(b)))
        if k == 8:                                       # where the lift will take him
            for a, b, way in self.map.ride(n.x, n.y):
                if 0 <= a < self.map.W and 0 <= b < self.map.H:
                    best = min(best, (f.at(a, b, 8, n.run) if isinstance(f, RunField) else int(f[b, a, 8])) + int(way * 10))
        return best / 10

    def gone_for(self, n):
        """the pegs that fell, and the one he stands on, which is about to"""
        cx, cy = self.map.cell(n.x, n.y)
        return frozenset(i for i in self.map.pegs if i in n.gone) | {i for i, (a, b) in self.map.pegs.items() if len(a) and abs(a[0] - cy) < 3 and b.min() - 1 <= cx <= b.max() + 1}

    def reach_from(self, n):
        up = (11 if self.map.cat else 8) if n.ground or n.climb or n.st == 15 else self.falling(n) if n.vy > 0 else 0
        s = [self.map.state(x, y, up) for x, y in self.map.near(n.x, n.y)]
        cx, cy = self.map.cell(n.x, n.y)                 # (the peg he stands on is about to fall)
        gone = n.gone | {i for i, (a, b) in self.map.pegs.items() if len(a) and abs(a[0] - cy) < 3 and b.min() - 1 <= cx <= b.max() + 1}
        return self.map.nearest(s, True, gone=gone)

    def cost_to(self, dm, t):
        return min((int(dm[y, x]) for x, y in self.cells[t]), default=INF)

    fight, nip, by_nip, hit_up, dives, lost_now, group, by_hop = False, 0, {}, False, False, None, frozenset(), frozenset(); spares = 12

    def gets_away(self, n):
        """a peg or a stone that is about to give way: can he still leave it? (after a long fall he stands stunned)"""
        cx, cy = self.map.cell(n.x, n.y)
        if not n.ground and n.mode() == 2 or not self.map.brittle[max(cy - 1, 0):cy + 2, max(cx - 1, 0):cx + 2].any(): return True
        stay = lambda k: dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=k, stop="n", hit=0)
        for wait in (0, 14, 28, 42):
            q = self.run(n, stay(wait)) if wait else n
            if q is None or q.end: return False
            ok = False
            for d in (1, -1):
                a = self.run(q, dict(d1=d, t1=999, d2=0, jump=30, up=0, steps=420, stop="gc", hit=0))
                if a is not None:
                    ok |= not a.end and a.mode() != 2 and abs(a.x - n.x) > 40
                    if not a.end: self.kill(a)
                if ok: break
            if q is not n: self.kill(q)
            if ok: return True
        return False

    def hop(self, root, goal, cells, wide=12):
        """from peg to peg one way without letting go of the key: the steps on the ground add up to a run-up.
        On each peg a few ways to go on are kept, those with more of a run first."""
        gx = cells[0][0] * 16; d = 1 if gx > root.x else -1
        front = [root]
        root.hops = 0
        def one(a):                                      # (what is of no use goes at once: each is a process)
            q = self.run(*a)
            if q is None or q.end or goal(q) or q.ground and (q.x - q.parent.x) * d >= 40 and q.y < q.parent.y + 100: return q
            if a[0].hops >= 99: print("       miss from %d run %d lead %d jump %d: %d,%d" % (a[0].x, a[0].run, a[1]["lead"], a[1]["jump"], q.x, q.y), flush=True)
            self.kill(q); return None
        for level in range(14):
            new = {}
            jobs = [(n, dict(d1=d, t1=999, d2=0, jump=j, up=0, steps=140, stop="gc", hit=0, lead=lead)) for n in front for lead in (0, 3, 6, 9, 12, 15, 18, 22) + ((30, 38, 46) if n is root else ()) for j in (5, 12, 24, 32)]
            if level > 5: jobs += [(n, dict(d1=d, t1=lead + t, d2=0, jump=32, up=0, steps=140, stop="gc", hit=0, lead=lead)) for n in front for lead in (0, 4, 8) for t in (12, 16, 20, 24, 28)]
            with ThreadPoolExecutor(self.a.jobs) as pool: got = list(pool.map(one, jobs))
            for q in got:
                if q is None or q.end: continue
                if goal(q) and len(q.picked) >= max(len(o.picked) for o in got if o is not None and not o.end and goal(o)):
                    for o in got:
                        if o is not None and not o.end and o is not q: self.kill(o)
                    return q, 0
                new.setdefault((int(q.x // 12), int(q.y // 50)), []).append(q)
            keep, known = [], set()
            for k, v in new.items():
                v.sort(key=lambda q: (-len(q.picked), -min(abs(q.run), 100), q.step)); some = []
                for q in v:
                    sig = (round(q.x), round(q.run), q.step)
                    if sig in known or len(some) >= 1: self.kill(q)
                    else: known.add(sig); some.append(q)
                keep += some
            keep.sort(key=lambda q: -(60 * len(q.picked) + min(abs(q.run), 100) + q.x * d / 100))
            for q in keep[wide:]: self.kill(q)
            front = keep[:wide]
            for q in front: q.hops = level + 1
            print("    hop %d: %s" % (level + 1, " ".join("%d,%d/%d+%d" % (q.x, q.y, abs(q.run), len(q.picked - root.picked)) for q in front[:8])), flush=True)
            if not front: break
        return None, 0

    def with_blow(self, root, t, u, keep, max_runs):
        """a gull (-t) that flies where the way to treasure u leads: that way first, then the same again, later and
        with blows, until the gull falls on the way"""
        self.allow_lost, slack = 0, self.slack; self.slack = 9; self.spares = 400; self.dives = self.fight = False
        way, _ = self.go(root, lambda n: u in n.picked, self.cells[u], keep - {t}, max_runs, run=True)
        self.slack = slack; self.spares = 12
        if way is None: print("    no way to %d without losses" % u, flush=True); return None, 0
        moves, p, need = [], way, way.picked & self.placed
        while p is not root: moves.append(p.move); p = p.parent
        moves.reverse(); dm = self.reach_from(way); print("    best_lost", _, "runs", self.runs, "lost on it:", *[k for k in keep - {t} if k not in way.picked and self.cost_to(dm, k) >= INF])
        print("    a way to %d: %d moves, %d steps" % (u, len(moves), way.step - root.step), flush=True)
        def replay(wait):
            q = self.run(root, dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=wait, stop="n", hit=0)) if wait else root
            line = [q]
            for m in moves:
                q = self.run(q, m) if q is not None and not q.end else None
                if q is None: break
                line.append(q)
            ok = q is not None and not q.end and need <= q.picked; good = q if ok and t in q.picked else None
            if ok and good is None:
                for i in range(len(moves) - 1, max(len(moves) - 7, -1), -1):
                    near = [n for n in line[i:i + 2] if -t in n.loot and abs(n.loot[-t][0] - n.x) < 260 and abs(n.loot[-t][1] - n.y) < 200]
                    if not near: continue
                    for at in (0, 6, 12, 18, 24):
                        a = self.run(line[i], dict(moves[i], hit=1, at=at, blows=4)); chain = [a]
                        for m in moves[i + 1:]:
                            if a is None or a.end: break
                            a = self.run(a, m); chain.append(a)
                        if a is not None and not a.end and need | {t} <= a.picked: good = a; break
                        for n in chain:
                            if n is not None: self.kill(n)
                    if good is not None: break
            use, p = set(), good
            while p is not None and p is not root: use.add(id(p)); p = p.parent
            for n in line:
                if n is not None and n is not root and id(n) not in use: self.kill(n)
            return good
        got = None
        for w in range(0, 1200, 8 * self.a.jobs):
            for q in self.pool2.map(replay, range(w, w + 8 * self.a.jobs, 8)):
                if q is None: continue
                if got is None: got = q; print("    the gull falls after %d steps" % (q.step - way.step), flush=True)
            if got is not None: break
        self.kill(way)
        return got, 0

    def sweep(self, node):
        """copies of the game that nobody needs any more"""
        for i in os.listdir(self.dir):
            if i.isdigit() and i not in ("0", node.id): n = Node(); n.id = i; self.kill(n)

    def go(self, root, goal, cells, keep, max_runs, w=1.6, run=False, then=None):
        """best-first search from root until goal(node); keep: treasure that must stay reachable;
        then: what comes next while the catnip just taken lasts"""
        def in_time(n):
            was = self.map.cat; self.map.boost(n.cat > 90)
            c = self.cost_to(self.reach_from(n), then) / 10; self.map.boost(was)
            return c if c < n.cat * .85 else INF
        if run:
            f = self.map.run_field(cells, root.x, root.y, root.gone)
            if not f.ok or self.cost_at(f, root) >= INF / 10: return None, 0
        else: f = self.map.field([self.map.state(x, y, k) for x, y in cells for k in (*range(12), *range(RISE, K))], False, gone=root.gone)
        heap, cnt, seen, alive, found = [], itertools.count(), {}, [], None
        if self.map.cat and keep:                        # (no loss: what this catnip is too short for anyhow)
            far = self.reach_from(root); far = {t for t in keep if self.cost_to(far, t) / 10 > root.cat}
            if far:
                self.map.boost(False); low = self.reach_from(root); self.map.boost(True)
                keep = {t for t in keep if t not in far or self.cost_to(low, t) < INF}
        best_lost, spare, start_runs = 10 ** 9, 0, self.runs
        near, h0, self.partial = None, self.cost_at(f, root), None
        def push(n):
            g = n.step - root.step - 60 * len(self.group & n.picked) - (30 * n.hits if self.fight else 0)          # (some enemies take eight blows)
            timed, ends = self.is_timed(n) or self.dives, {}
            cx, cy = self.map.cell(n.x, n.y)
            ladder = bool((self.map.fl[max(cy - 3, 0):cy + 6, max(cx - 2, 0):cx + 3] & 4).any())
            if n.ground:                                 # crates in the way, or treasure in them: the sword
                for x, y in list(n.loot.values()) + self.crates:
                    if abs(x - n.x) < (72 if self.fight else 100) and abs(y - n.y - 10) < 70 and n.hits < (30 if self.fight else 12) and (n.step - root.step) < (2000 if self.fight else 900):
                        d = 1 if x > n.x else -1
                        heapq.heappush(heap, (g + self.cost_at(f, n) * w - 30, next(cnt), n, dict(d1=d, t1=3, d2=0, jump=0, up=0, steps=40, stop="n", hit=1), 0))
                        break
                if self.fight:                           # blow after blow from where he stands
                    for x, y in n.loot.values():
                        if abs(x - n.x) < 170 and abs(y - n.y - 10) < 70 and n.hits < 30:
                            for i, k in enumerate((4, 8, 12)): heapq.heappush(heap, (g - 200 + 60 * i + 8 * n.hits, next(cnt), n, dict(d1=1 if x > n.x else -1, t1=3, d2=0, jump=0, up=0, steps=30 * k, stop="n", hit=1, blows=k), 0))
                            break
                    if self.dives:                       # it is beside him: quick blows to both sides, a step first
                        for x, y in n.loot.values():
                            if abs(x - n.x) < 150 and abs(y - n.y) < 70 and n.hits < 30:
                                for d in (1, -1):
                                    for at, t1 in ((1, 2), (6, 2), (6, 6), (12, 2), (12, 12), (18, 2)): heapq.heappush(heap, (g - 150 + abs(at - 6) + (0 if d * (x - n.x) > 0 else 6), next(cnt), n, dict(d1=d, t1=t1, d2=0, jump=0, up=0, steps=at + 16, stop="n", hit=1, at=at), 0))
                                break
                    if self.dives:                       # it comes down to him: a blow when it is there
                        for x, y in n.loot.values():
                            if abs(x - n.x) < 300 and 40 < n.y - y < 330 and n.hits < 30:
                                for at in range(8, 100, 8): heapq.heappush(heap, (g + self.cost_at(f, n) * w - 20 + at / 2, next(cnt), n, dict(d1=1 if x > n.x else -1, t1=3, d2=0, jump=0, up=0, steps=at + 24, stop="n", hit=1, at=at), 0))
                                break
                    # one that flies over him: a blow in a jump
                    for x, y in n.loot.values():
                        if abs(x - n.x) < (230 if self.dives else 130) and (-40 if self.dives else 40) < n.y - y < 230 and n.hits < 30:
                            for d in ((1, -1) if abs(x - n.x) > 25 else (0, 1, -1)):
                                for at in ((3, 8, 14, 22, 30) if self.dives else (14, 22, 30)): heapq.heappush(heap, (g + self.cost_at(f, n) * w - 20 + at / 10 + (8 if d * (x - n.x) < 0 else 0), next(cnt), n, dict(d1=d, t1=999, d2=0, jump=30, up=0, steps=60, stop="g", hit=1, at=at), 0))
            if n.ground and self.hit_up:                 # a crate over him: a blow at the top of the jump
                for x, y in n.loot.values():
                    if abs(x - n.x) < 130 and 140 < n.y - y < 260 and n.hits < 12:
                        for d in (0, 1 if x > n.x else -1):
                            for at in (22, 26, 30, 34, 38): heapq.heappush(heap, (g + self.cost_at(f, n) * w - 20 + abs(at - 30) / 10, next(cnt), n, dict(d1=d, t1=999 if abs(x - n.x) > 70 else 12, d2=0, jump=36, up=0, steps=110, stop="g", hit=1, at=at), 0))
            if n.ground and n.lifts:      # jumps worked out to end on a lift that comes round
                ways = []
                for T, d, t1, t, x, y, i, j in self.map.jumps_to_lifts(n.x, n.y, n.lifts):
                    px, py = self.map.loops[i][:2]; h = INF
                    for k in range(0, len(px), 12):
                        a, b = self.map.cell(px[(j + k) % len(px)] + x - px[j], py[(j + k) % len(py)])
                        if 0 <= a < self.map.W and 0 <= b < self.map.H: h = min(h, (f.at(a, b, 8, 0) if isinstance(f, RunField) else int(f[b, a, 8])) + 10 * k)
                    if h < INF: ways.append((T + t + w * h / 10, T, d, t1))
                ways.sort()
                for h, T, d, t1 in ways[:10]:
                    heapq.heappush(heap, (g + h - 80, next(cnt), n, dict(d1=d, t1=T + t1 if t1 < 999 else 999, d2=0, jump=30, up=0, steps=T + 140, stop="gc", hit=0, wait=T), 0))
            spring = n.ground and 0 <= cx < self.map.W and 0 <= cy < self.map.H and bool(self.map.fl[cy, cx] & 16)
            if spring:
                heapq.heappush(heap, (g + self.cost_at(f, n) * 1.0, next(cnt), n, dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=330, stop="a", hit=0), 0))
            for m in self.moves(n) + ([dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=i, stop="n", hit=0) for i in (6, 15)] + [dict(d1=0, t1=999, d2=0, jump=0, up=1, steps=i, stop="n", hit=0) for i in (30, 90)] if self.on_lift(n) else []):
                if m["steps"] == 3 and home > 100 and n.st != 15 and self.cost_at(f, n) > 100: continue
                if not timed and n.st != 15 and not (m["d1"] or m["jump"] or m["up"]): continue
                if m["up"] and not m["jump"] and n.ground and not ladder and not (m["up"] > 0 and self.on_lift(n)): continue
                p, end = self.map.predict(f, n.x, n.y, n.mode(), n.vy, n.run, m, w); p /= 10
                if end in ends and n.st != 15 and (m["d1"] or m["jump"]): p += 40 * ends[end]     # (much the same as another move)
                ends[end] = ends.get(end, 0) + 1
                if p > 1e6: p = w * self.cost_at(f, n) + m["steps"] + 150
                if m["steps"] <= 60 and not m["d1"] and not m["jump"] and not m["up"]: p += 5
                heapq.heappush(heap, (g + p, next(cnt), n, m, 0))
            if run and n.ground:                         # some steps on the ground first: only those count for the run-up
                for d in (-1, 1):
                    for lead in (5, 9, 13, 17):
                        for j in (24, 12):
                            mm = dict(d1=d, t1=999, d2=0, jump=j, up=0, steps=140, stop="gc", hit=0, lead=lead)
                            p, _ = self.map.predict(f, n.x + 4.5 * lead * d, n.y, n.mode(), n.vy, n.run + lead * d if n.run * d >= 0 else lead * d, mm, w)
                            if p < 1e7: heapq.heappush(heap, (g + lead + p / 10, next(cnt), n, mm, 0))
        home, visits = self.cost_at(f, root), {}
        push(root)
        while heap and self.runs - start_runs < max_runs:
            batch = []
            while heap and len(batch) < self.a.jobs:     # the more tried from one place, the later it comes again
                p, c, n, m, was = heapq.heappop(heap)
                place = (int(n.x // 48), int(n.y // 48)); tries = visits.get(place, 0)
                if tries > was + 2: heapq.heappush(heap, (p + self.a.spread * (tries - was), c, n, m, tries)); continue
                visits[place] = tries + 1; batch.append((p, c, n, m))
            if len(alive) > self.a.alive:                # each is a process: only the most promising stay
                heap.sort(); del heap[len(heap) // 2:]
                use = {id(b[2]) for b in heap} | {id(b[2]) for b in batch} | {id(found)} | ({id(near[1])} if near else set())
                for q in alive:
                    if id(q) not in use: self.kill(q)
                alive = [q for q in alive if id(q) in use]
            for (p, _, par, m), n in zip(batch, self.pool.map(lambda b: self.run(b[2], b[3]), batch)):
                if n is None: continue
                if n.end:
                    if self.finishing: found, best_lost, n.id = n, 0, None; n.x, n.y = par.x, par.y
                    continue
                if abs(n.x - par.x) + abs(n.y - par.y) > 1500:   # a warp: he hangs there until the picture is back
                    n = self.after_warp(n)
                    if n is None: continue
                alive.append(n)
                if goal(n):
                    lost = 0
                    if then is not None:                 # the way he comes down from which it is nearest
                        way = [n] if n.mode() != 2 else [q for q in (self.run(n, dict(d1=d, t1=t1, d2=d2, jump=0, up=up, steps=420, stop="gc", hit=0)) for up in (0, -1)
                               for d, t1, d2 in ((-1, 999, 0), (1, 999, 0), (0, 999, 0), (-1, 8, 0), (1, 8, 0), (-1, 16, 0), (1, 16, 0))) if q and not q.end and q.mode() != 2]
                        cost = {id(q): in_time(q) for q in way}
                        n = min(way, key=lambda q: cost[id(q)], default=None)
                        for q in way:
                            if q is not n: self.kill(q)
                        if n is not None: alive.append(n)
                        if n is None or cost[id(n)] >= INF: continue
                    if n.mode() == 2 and n.st != 15:     # still in the air: is there somewhere to land?
                        for d, t1, up in ((0, 999, 0), (1, 999, 0), (-1, 999, 0), (1, 12, 0), (-1, 12, 0), (1, 999, -1), (-1, 999, -1)):
                            q = self.run(n, dict(d1=d, t1=t1, d2=0, jump=0, up=up, steps=420, stop="gc", hit=0))
                            if q and not q.end and abs(q.x - n.x) + abs(q.y - n.y) > 1500 and q.mode() == 2: q = self.after_warp(q)     # (down into a warp)
                            if q and not q.end and q.mode() != 2: break
                            if q and not q.end: self.kill(q)
                        else: continue
                        n = q; alive.append(n)
                    if not n.end and not self.gets_away(n): continue
                    if keep:
                        dm = self.reach_from(n)
                        others = set(self.by_hop).union(*(self.by_nip.get(i, ()) for i in n.nips)) if self.map.cat else ()     # (another catnip will do for these)
                        cost = {t: self.cost_to(dm, t) / 10 for t in keep if t not in n.picked and t not in others}
                        if self.map.cat and any(n.cat < c * 1.3 for c in cost.values()):      # (what takes a catnip and is too far for it now)
                            self.map.boost(False); low = self.reach_from(n); self.map.boost(True)
                            for t, c in cost.items():
                                if n.cat < c * 1.3 and self.cost_to(low, t) >= INF: cost[t] = INF
                        lost = sum(1 for c in cost.values() if c >= INF / 10)
                        if lost < best_lost: self.lost_now = ([t for t, c in cost.items() if c >= INF / 10][:12], n.cat, int(n.x), int(n.y), n.step)
                    lost += sum(len(self.by_nip.get(i, set()) - n.picked) for i in root.nips if i not in n.nips and i != self.nip)     # (taken for nothing)
                    if lost < best_lost: best_lost, found = lost, n
                    continue
                key = (int(n.x // 20), int(n.y // 20), n.mode(), n.st == 15, n.step // 12 if self.dives else 0 if not self.is_timed(n) else n.step // 6 if self.on_lift(n) else n.step // 30, int(n.run / 30) if run else 0)
                if m["hit"]: n.hits = n.parent.hits + m.get("blows", 1); key += (n.hits,)
                else: n.hits = n.parent.hits; key += (n.hits,)
                if self.group: key += (tuple(sorted(self.group & n.picked)),)
                if key in seen and seen[key] <= n.step: continue
                seen[key] = n.step
                push(n)
                h = self.cost_at(f, n)
                if n.mode() != 2 and h < (near[0] if near else h0 - 20): near = (h, n)
            if found is not None:
                spare += 1
                if best_lost <= self.allow_lost or spare > self.spares: break
        if found is None and near:                       # not there yet, but on the way
            dm = self.reach_from(near[1])
            if sum(1 for t in keep if t not in near[1].picked and self.cost_to(dm, t) >= INF) <= self.allow_lost: self.partial = near[1]
        if best_lost > self.allow_lost + self.slack: found = None
        for n in alive:
            if n is not found and n is not self.partial: self.kill(n)
        return found, best_lost

    # --- the whole level --------------------------------------------------
    def lines(self, n):
        out = []
        while n is not None and n.parent is not None:
            out.append([(n.parent.step + t, k) for t, k in n.events]); n = n.parent
        r = []
        for part in reversed(out):
            for s, k in part:
                r.append("@%d %s" % (s, "cmd " + k[1:] if k[0] == "!" else ("down " if k[0] == "+" else "up ") + k[1:]))
        return r

    def save(self, node, base, mark=None):
        L = base + self.lines(node)
        if mark is not None:                             # finished: the count before the last way, the state stays at it
            keys = sorted(L + ["@%d treasure" % mark], key=lambda l: int(l[1:].split()[0]))
            open(self.a.out, "w").write("\n".join(self.header(node) + keys) + "\n@%d quit\n" % (node.step + 300))
            return
        with open(self.a.out, "w") as f:
            f.write("\n".join(self.header(node) + L) + "\n@%d treasure\n@%d quit\n" % (node.step + 60, node.step + 120))
        t = self.a.out + ".state"
        if os.path.exists(t) and node.step // 250 != json.load(open(t))["step"] // 250: os.replace(t, t + "%d" % (node.step // 250 * 250))   # to go back to
        json.dump(dict(step=node.step, x=node.x, y=node.y, held=sorted(node.held), cheat=node.cheat, lines=L, failed=sorted(self.failed), picked=sorted(node.picked), placed={t: self.map.treasure[t] for t in self.placed}),
                  open(self.a.out + ".state", "w"))

    def header(self, n):
        return ["# Level %d from the spawn, picking up the treasure on the way: %d of %d placed in the level." % (self.a.level, len(n.picked & self.placed), len(self.placed)),
                "# Assisted: health recovery and temporary invulnerability, no teleport, speed or jump modifiers.",
                "# Keys found by scripts/routes/find_route.py (branches of the running game), so some moves look odd.",
                "# RECLAW_FAST=1 RECLAW_WINDOW=320x180@0.25 RECLAW_PHYSICS=tiles5",
                "wait 2000", "level %d" % self.a.level, "waitplay", "@1 steprand", "@20 cmd godhits"]

    def finish(self, node, base):
        """to the end of the level: its piece of the map, or the way to the boss (--end WARP)"""
        self.finishing, self.slack, self.allow_lost, before = True, 10 ** 6, 0, node
        if self.a.end: goal, cells = (lambda n: self.a.end in n.gone), [(c, d) for c, d in self.map.near(*self.map.warps[self.a.end][:2])] if self.a.end in self.map.warps else []
        else:
            goal = lambda n: False
            cells = [c for i, (x, y, name) in self.map.actors.items() if "MAPPIECE" in name for c in self.map.pick_cells(i, (x, y))]
        for step in range(60 if cells else 0):
            for k in (1, 3, 9):
                n, _ = self.go(node, goal, cells, set(), self.a.runs * k, run=step % 3 == 2)
                if n is None: n = self.partial
                if n is None: n, _ = self.go(node, goal, cells, set(), self.a.runs * k, run=True); n = n or self.partial
                if n is not None: break
            if n is None: break
            done = n.end or goal(n); node = n
            print("finish: step %d at %d,%d%s" % (n.step, n.x, n.y, " - the end" if done else ""), flush=True)
            if done:
                self.save(node, base, mark=node.parent.step)
                return node
        self.save(before, base)
        print("the end of the level not reached")
        return before

    def main(self):
        base, node = [], None
        self.failed = {}
        if self.a.resume and os.path.exists(self.a.out + ".state"):
            st = json.load(open(self.a.out + ".state")); base = st["lines"]
            node = self.start(base, st["step"]); node.held = frozenset(st["held"]); node.cheat = st["cheat"]
            there = set(LevelMap(os.path.join(self.dir, "dump.txt")).treasure) | {-i for i in node.loot}
            self.before = frozenset(int(k) for k in st["placed"] if int(k) not in there); node.picked |= self.before
            if st.get("x") is not None and abs(node.x - st["x"]) + abs(node.y - st["y"]) > .1: sys.exit("resume: Claw at %.1f,%.1f, was at %.1f,%.1f" % (node.x, node.y, st["x"], st["y"]))
        else: node = self.start()
        self.map = LevelMap(os.path.join(self.dir, "dump.txt"), self.survey(node))
        if self.a.resume and base: self.map.treasure.update({int(k): tuple(v) for k, v in st["placed"].items()})
        self.map.treasure.update({-i: p for i, p in node.loot.items()})
        self.carriers = {-t for t in self.map.treasure if t < 0}
        for i in node.drops: self.map.treasure.pop(i, None)
        self.placed = set(self.map.treasure)
        print("%d placed, %d crates and enemies with treasure" % (sum(t > 0 for t in self.placed), len(self.carriers)), flush=True)
        self.crates = [(x, y) for i, (x, y, name) in self.map.actors.items() if "/CRATES/" in name and i not in node.loot]
        self.cells = {t: self.map.pick_cells(t) if t > 0 else [] for t in self.placed}
        self.nips = set(node.nips)
        for i, p in node.loot.items(): self.map.treasure[-i] = p; self.cells[-i] = self.map.hit_cells(p, "dive" if "eagull" in self.map.actors[i][2] else False)
        self.map.boost(False); low = self.reach_from(node)
        self.map.boost(True); high = self.reach_from(node); self.map.boost(False)
        self.above = set()                               # crates on a floor he can't get to, but can hit from below in a jump
        for i, p in node.loot.items():
            if self.cost_to(high, -i) >= INF and "CRATES" in self.map.actors[i][2]:
                self.cells[-i] = self.map.hit_cells(p, True)
                if self.cost_to(high, -i) < INF: self.above.add(-i)
        if self.above: print("from below:", *sorted(self.above))
        only = {t for t in self.placed if t in self.cells and self.cost_to(low, t) >= INF and self.cost_to(high, t) < INF}     # (a catnip jump and nothing less)
        print("only with catnip:", " ".join("%d:%d,%d" % ((t,) + tuple(map(int, self.map.treasure[t]))) for t in sorted(only)))
        print("no way seen:", " ".join("%d:%d,%d" % ((t,) + tuple(map(int, self.map.treasure[t]))) for t in sorted(self.placed) if t > 0 and self.cost_to(high, t) >= INF), flush=True)
        by_nip = self.by_nip = {}                            # what is worth taking a catnip for
        self.map.boost(True)
        for i, (x, y) in node.nips.items():
            dm = self.map.field([self.map.state(a, b, 11) for a, b in self.map.pick_cells(NIP + i, (x, y))], True).min(axis=2)
            by_nip[i] = {t for t in only if self.cost_to(dm, t) < (17000 if self.map.actors.get(i, ("",) * 3)[2].endswith("2") else 8500)}
            print("catnip at %d,%d: %d of them" % (x, y, len(by_nip[i])), flush=True)
        self.map.boost(False)
        reach, self.only, gone_now = {}, only, [frozenset()]
        def reach_of(t):
            if t not in reach:
                dm = self.map.nearest([self.map.state(x, y) for x, y in self.cells[t]], True, gone=gone_now[0])
                reach[t] = {u for u in self.placed if self.cost_to(dm, u) < INF}
            return reach[t]
        parts, two = {}, ThreadPoolExecutor(2)
        budget, tried, hard, here, self.slack = 1, {}, self.failed, 0, 1
        again, waited = {}, set()
        def number(e):
            e = e.strip("!~").split("&")[0].split("+")[0]
            if e[0] != "@": return int(e)
            x, y = (int(v) // 16 for v in e[1:].split("/")); return SPOT + x * 10000 + y
        nexts = [(number(e.split(":")[0]) if ":" in e else None, number(e.split(":")[-1])) for e in self.a.next.split(",") if e]
        force = {number(e.split(":")[-1]) for e in self.a.next.split(",") if e and "~" in e.split(":")[-1]}
        on_way = {number(e.split(":")[-1]): int(e.split("&")[1].strip("!~")) for e in self.a.next.split(",") if "&" in e}
        also = {number(e.split(":")[-1]): {int(v) for v in e.split(":")[-1].strip("!~").split("+")} for e in self.a.next.split(",") if "+" in e}
        for _, t in nexts:
            if t > SPOT:
                x, y = (t - SPOT) // 10000, (t - SPOT) % 10000
                self.cells[t] = [(x + c, y + d) for d in (-1, 0, 1) for c in (-3, -2, -1, 0, 1, 2, 3)]; self.map.treasure[t] = (x * 16 + 8, y * 16 + 8)
        for t in force:                                  # (what the forced way gets without a catnip)
            if t in self.cells:
                dm = self.map.nearest([self.map.state(x, y) for x, y in self.cells[t]], True)
                self.by_hop |= {u for u in only if self.cost_to(dm, u) < INF}
        exact = {number(e.split(":")[-1]) for e in self.a.next.split(",") if e.endswith("!")}
        while time.time() - self.t0 < self.a.minutes * 60 and not self.a.only_finish:
            nexts = [e for e in nexts if e[1] not in node.picked]
            if nexts and nexts[0] == (None, 0) and not node.drops:          # stand until the catnip ends
                q = self.run(node, dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=60, stop="n", hit=0)) if node.cat > 0 else None
                if q is not None: self.kill(node); node.id = None; node = q
                else: nexts.pop(0); self.save(node, base)
                continue
            if self.map.cat != (node.cat > 40): self.map.boost(node.cat > 40); reach.clear()
            g = self.gone_for(node)
            if g != gone_now[0]: gone_now[0] = g; reach.clear()
            left = self.placed - node.picked | set(node.drops)
            if self.a.hold:                              # (what would be in the way of something else)
                left -= {int(i) for h in self.a.hold.split() for i in h.split(":")[0].split(",") if any(int(w) not in node.picked for w in h.split(":")[1].split("+"))}
            for i, p in node.nips.items():
                if by_nip.get(i, set()) - node.picked and not self.map.cat:
                    t = NIP + i; left.add(t); self.map.treasure[t] = p; self.cells[t] = self.map.pick_cells(t, p)
            for t, p in list(node.drops.items()) + [(-i, p) for i, p in node.loot.items()]:      # (these move)
                self.map.treasure[t] = p; c = self.map.pick_cells(t, p) if t > 0 else self.map.hit_cells(p, "dive" if "eagull" in self.map.actors[-t][2] else t in self.above)
                if c != self.cells.get(t): self.cells[t] = c; reach.pop(t, None)
            dm = self.reach_from(node)
            cost = {t: self.cost_to(dm, t) / 10 for t in left}
            now = {t for t in left if cost[t] < INF / 10}
            fresh = {u for u in node.drops if u not in now} - waited      # still flying: where will it lie?
            if fresh and not (self.map.cat and self.above & left) and node.ground and not self.is_timed(node) and not self.on_lift(node):
                waited |= fresh; q = self.run(node, dict(d1=0, t1=999, d2=0, jump=0, up=0, steps=40, stop="n", hit=0))
                if q is not None and not q.end and q.ground: self.kill(node); node.id = None; node = q; continue
            cand = [t for t in now if hard.get(t, 0) < (2 if self.slack == 1 else 1) and tried.get(t, 0) < 99]
            if not cand:                                 # last: also what cuts off some of the rest
                if self.slack > 1 or not now: break
                self.slack, tried, hard = 10 ** 6, {}, {}; print("now the ones that cut off others", flush=True)
                continue
            # among pegs that fall under him: from the top down, or what is above is lost
            pegs = [self.map.actors[i][:2] for i in self.map.pegs if i not in node.gone]
            place = self.map.treasure
            high = [place[t] for t in now if any(abs(a - place[t][0]) < 110 and -20 < b - place[t][1] < 190 for a, b in pegs)] if pegs else []
            top = {}
            for t in cand:
                x, y = place[t]
                top[t] = self.a.top * sum(1 for a, b in high if abs(a - x) < 800 and 40 < y - b < 1500) if (x, y) in high else 0
            worth = {t for t in now if not hard.get(t, 0)}       # (the ones that failed hold nothing back)
            base_of = {t: cost[t] + top[t] - (600 if self.map.cat and (t in only or t in node.drops) else 0) + (150 if t > NIP else 0) + 500 * hard.get(t, 0) for t in cand}
            lost, score, first = {}, {}, []              # (losses are slow to count: only as far as one could still win)
            near = sorted(cand, key=base_of.get)
            for i in range(0, min(len(near), 100), 2):
                if len(first) == 4 and base_of[near[i]] >= score[first[-1]]: break
                for t, u in zip(near[i:i + 2], two.map(reach_of, near[i:i + 2])): lost[t] = len(worth - u); score[t] = base_of[t] + 120 * lost[t]
                first = sorted(score, key=score.get)[:4]
            todo = [t for t in first if tried.get(t, 0) < budget]
            if not todo:                                 # all of them failed from here: look longer, then leave them
                budget *= 2
                if budget > (2 if self.slack == 1 else self.a.effort):
                    for t in first: tried[t] = 99; hard[t] = hard.get(t, 0) + 1
                    budget = 1
                continue
            t = todo[0]
            nxt = [e for e in nexts if (e[1] in now or e[1] in force or e[1] > SPOT) and (e[0] is None or e[0] in node.picked or e[0] in node.gone)]
            def rests(p):                                # (not on its way down past an edge)
                cx, cy = self.map.cell(p[0], p[1] - 32); return bool(self.map.fl[cy:cy + 7, cx].any())
            near_by = [u for u in node.drops if u in now and rests(node.drops[u]) and cost[u] < 45 and hard.get(u, 0) == 0 and tried.get(u, 0) == 0 and len(worth - reach_of(u)) <= (len(worth - reach_of(nxt[0][1])) if nxt else 0) + bool(self.map.cat)]
            if near_by and (nxt or self.map.cat) and not (nxt and nxt[0][1] in self.above): nxt = []; t = min(near_by, key=lambda u: cost[u]); lost.setdefault(t, len(worth - reach_of(t)))      # (what just fell out first)
            then = None
            if nxt and NIP < nxt[0][1] < SPOT: then = next((e[1] for e in nexts if e[0] == nxt[0][1]), None)
            strict = bool(nxt) and nxt[0][1] in exact
            if nxt: nexts.remove(nxt[0]); again[nxt[0]] = again.get(nxt[0], 0) + 1; t = nxt[0][1]; parts[t] = 2; lost[t] = len(worth - reach_of(t))
            self.allow_lost = 0 if strict else lost[t]
            self.nip = t - NIP if NIP < t < SPOT else 0
            self.hit_up = t in self.above; self.dives = t < 0 and "eagull" in self.map.actors[-t][2]
            self.fight = t < 0 and "CRATES" not in self.map.actors[-t][2]
            r0, t0 = self.runs, time.time(); self.group = also[t] if nxt and t in also else frozenset()
            self.lost_now = None
            keep = worth
            goal = (lambda n: also[t] <= n.picked) if nxt and t in also else (lambda n: t in n.picked) if t < SPOT else lambda n: n.ground and self.map.cell(n.x, n.y) in self.cells[t]
            if t not in cost: cost[t] = self.cost_to(dm, t) / 10
            n = None                                     # sent to and fro before: a run-up is what it takes, maybe
            if t in on_way: n, l = self.with_blow(node, t, on_way[t], keep, 3 * self.a.runs)
            if t in force: n, l = self.hop(node, goal, self.cells[t])
            if n is None and parts.get(t, 0) >= 2 and not self.map.cat: n, l = self.go(node, goal, self.cells[t], keep, 3 * self.a.runs * budget, run=True, then=then)
            if n is None: n, l = self.go(node, goal, self.cells[t], keep, self.a.runs * budget, then=then)
            if n is None and self.partial is None: n, l = self.go(node, goal, self.cells[t], keep, self.a.runs * budget, run=True, then=then)
            part = n is None and self.partial is not None and here < 25 and t not in force          # (what is forced: all of the way or nothing)
            if n is None and self.partial is not None and not part: self.kill(self.partial)
            if n is None and not part:
                x, y = self.map.treasure[t]              # its neighbours would fail the same way
                for u in cand if t > 0 else [t]:         # (not so with crates: another one may be lower)
                    if abs(self.map.treasure[u][0] - x) + abs(self.map.treasure[u][1] - y) < 160: tried[u] = max(tried.get(u, 0), budget)
                print("  %d at %d,%d not reached (%d runs, %.0f s) from %d,%d" % (t, x, y, self.runs - r0, time.time() - t0, node.x, node.y), flush=True)
                if self.lost_now: print("     (would lose %s; catnip %d at %d,%d step %d)" % self.lost_now, flush=True)
                continue
            if part and nxt and again[nxt[0]] < 4: nexts.insert(0, nxt[0])       # (only a part of the way: go on)
            if part: n, l, here = self.partial, 0, here + 1
            elif len(n.picked & self.placed) > len(node.picked & self.placed): here = 0
            p = n                                        # the states on the way are not needed any more
            while p is not node:
                p = p.parent
                if p.id is not None: self.kill(p)
                p.id = None
            node, budget = n, 1
            self.sweep(node)
            if t > SPOT and not part: self.before = self.before | {t}; node.picked = node.picked | {t}
            parts[t] = parts.get(t, 0) + 1
            if part and parts[t] > 3: tried[t] = 99; hard[t] = hard.get(t, 0) + 1
            if not part: parts, tried = {}, {}                      # (else two of them could send him to and fro for ever)
            self.save(node, base)
            print("%5.0fs step %d: %d/%d (%s%d, cost %.0f, %d runs) at %d,%d lost %d%s" % (time.time() - self.t0, node.step, len(node.picked & self.placed), len(self.placed), "towards " if part else "", t, cost[t], self.runs - r0, node.x, node.y, l, "".join("  %d lies at %d,%d" % (u, *p) for u, p in node.drops.items() if abs(p[0] - node.x) > 500)), flush=True)
        node = self.finish(node, base)
        left = sorted(self.placed - node.picked)
        print("end: %d of %d, step %d, %d runs, %.0f s" % (len(node.picked & self.placed), len(self.placed), node.step, self.runs, time.time() - self.t0))
        print("fell out and not picked up:", len(node.drops))
        print("left:", " ".join("%d:%d,%d" % ((t,) + tuple(map(int, self.map.treasure[t]))) for t in left))
        os.killpg(self.game.pid, 9)


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", required=True, help="game folder (scripts/stage_bundle.sh, make_reclaw_tree.sh, CLAW.REZ)")
    ap.add_argument("--exe", default="openclaw"); ap.add_argument("--level", type=int, required=True)
    ap.add_argument("--out", required=True); ap.add_argument("--work", default="/tmp/reclaw_search")
    ap.add_argument("--jobs", type=int, default=os.cpu_count()); ap.add_argument("--alive", type=int, default=100, help="game processes kept at a time"); ap.add_argument("--runs", type=int, default=200, help="moves tried for one treasure")
    ap.add_argument("--spread", type=float, default=3); ap.add_argument("--effort", type=int, default=9, help="how many times longer to look when nothing else is left")
    ap.add_argument("--minutes", type=float, default=60); ap.add_argument("--end", type=int, default=0, help="warp to the boss (its number in the dump); without it: the piece of the map")
    ap.add_argument("--next", default="", help="treasure to go for as soon as there is a way, before all the rest, with a run-up: ID,ID ... (A:ID - only when A is picked up or that warp is used; ! at the end: without losing any other; ~ID: though the map sees no way; @X/Y: a place to stand on; 0: wait until the catnip ends; -ID: a crate or an enemy, %d + ID: a catnip)" % NIP)
    ap.add_argument("--hold", default="", help="(as in --next) what to leave alone until others are picked up: ID,ID:OTHER+OTHER ...")
    ap.add_argument("--top", type=float, default=45, help="among falling pegs: how much each treasure higher up counts (steps); try others if some are lost there")
    ap.add_argument("--only-finish", action="store_true"); ap.add_argument("--resume", action="store_true")
    Search(ap.parse_args()).main()
