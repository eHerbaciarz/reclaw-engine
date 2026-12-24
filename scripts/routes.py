#!/usr/bin/env python3
"""Whole-level routes (tests/routes/*.txt) for the desktop (Linux) build.

    scripts/routes.py --game /tmp/rt check [l06 ...]    play them: does Claw still finish the level?
    scripts/routes.py --game /tmp/rt fix   [l06 ...]    play them again, mending the broken ones

    scripts/routes.py --game /tmp/rt find 7 [--via X,Y ...]   a new route, from the level's start to its end

A route is keys pressed at fixed steps, so every change of the physics breaks it. "fix"
does not need the old physics: beside each route lies its .path file (where Claw was
every few steps when it last worked), and the tool leads Claw along that path. It keeps
snapshots of the running game (the "fork" command of Autoplay.cpp), from each plays the
route's own keys, then the keys moved by a few steps, then others, and goes on from
whichever got furthest. Bosses are fought anew (their moves depend on chance), and the
gem is jumped for. A mended route is played from the start in a plain run before the
files are written; one that cannot be mended is left as it was.

"find" has no path to follow: it dumps the level's map, works out how far every place is
from the end (up only by jumps, ladders, ropes, springs, blowers) and searches towards it
the same way. --via: places to pass first, where that guess leads astray.

--game: folder with openclaw, data/<lang>/CLAW.REZ, ASSETS.ZIP ... as for physics_test.py,
        best a build without Box2D (-DRECLAW_NO_BOX2D=ON).
"""
import argparse, bisect, glob, heapq, math, os, random, re, select, signal, subprocess, sys, tempfile, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROUTES = os.path.join(REPO, "tests", "routes")
LOG_RE = re.compile(r"log pos=([-\d.]+),([-\d.]+) vel=([-\d.]+),([-\d.]+) st=(-?\d+) air=(-?\d+) climb=(-?\d+) "
                    r"ground=(-?\d+) hp=(-?\d+) anim=(.*?) score=(-?\d+) step=(\d+)")
BOSS_RE = re.compile(r"watch (\S+)#\d+ pos=([-\d.]+),([-\d.]+) .*anim=(.*) hp=(-?\d+) fr=")
GEM_RE = re.compile(r"watch \S*(?:GEM|Gem)#\d+ pos=([-\d.]+),([-\d.]+)")
BOSSES = {2: "LaRaux", 4: "Katherine", 6: "Wolvington", 8: "Gabriel", 10: "Marrow", 12: "Aquatis", 13: "RedTail", 14: "Omar"}
DONE = "states/booty"        # the score screen's sounds: the level is finished
CLIMB, ROPE = 5, 15          # ClawState
INVULNERABLE_EVERY = 800     # steps
SWORD_STEPS = 1750           # a magic sword lasts 30 s
CANNON_UP = "rise"           # (the animation of Gabriel's cannon while it aims at him)


def step_of(line):
    return int(line[1:].split(None, 1)[0])


def game_env(script, extra=None):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", LP_NUM_THREADS="0",
               RECLAW_AUTOPLAY=os.path.abspath(script), RECLAW_FAST="1", RECLAW_PHYSICS="tiles5",
               RECLAW_WINDOW="320x180@0.25",
               RECLAW_NO_SAVES="1",         # (nor the score, lives and dynamite of an earlier run)
               RECLAW_NO_SOUNDS="1")      # (the speeches' lengths time the boss fights; not every CLAW.REZ has them)
    env["LD_LIBRARY_PATH"] = "lib:" + env.get("LD_LIBRARY_PATH", "")
    env.update(extra or {})
    return env


class Sample:
    __slots__ = ("x", "y", "st", "air", "hp", "anim", "step")

    def __init__(self, m):
        self.x, self.y, self.st, self.air = float(m[1]), float(m[2]), int(m[5]), int(m[6])
        self.hp, self.anim, self.step = int(m[9]), m[10], int(m[12])


def samples(text):
    return [Sample(m) for m in LOG_RE.finditer(text)]


def play(game, script, log=None, timeout=1500):
    """One plain run. Returns (finished, samples)."""
    try:
        p = subprocess.run(["./openclaw"], cwd=game, env=game_env(script), stdin=subprocess.DEVNULL,
                           stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, errors="replace", timeout=timeout)
        out = p.stderr
    except subprocess.TimeoutExpired as e:
        out = (e.stderr or b"").decode(errors="replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
    if log:
        open(log, "w").write(out)
    return DONE in out.lower(), samples(out)


class Snapshots:
    """The running game, stopped at chosen steps (Autoplay.cpp, SnapshotServer)."""

    def __init__(self, game, lines, step):
        self.dir = tempfile.mkdtemp(prefix="routes_")
        os.mkfifo(self.dir + "/out")
        self.out = os.open(self.dir + "/out", os.O_RDWR | os.O_NONBLOCK)
        self.buf, self.n = "", 0
        boot = self.dir + "/boot.txt"
        open(boot, "w").write("\n".join(lines + ["@%d fork root" % step]) + "\n")
        self.proc = subprocess.Popen(["./openclaw"], cwd=game, env=game_env(boot, {"RECLAW_FORKDIR": self.dir}),
                                     stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                     stderr=open(self.dir + "/boot.log", "w"), start_new_session=True)
        if self.answer(300) != ("ready", "root"):
            self.close()
            sys.exit("the game did not start (%s/boot.log)" % self.dir)

    def answer(self, timeout=90):
        end = time.time() + timeout
        while "\n" not in self.buf:
            if not select.select([self.out], [], [], max(0, end - time.time()))[0]:
                return "timeout", ""
            self.buf += os.read(self.out, 4096).decode()
        line, self.buf = self.buf.split("\n", 1)
        what, name = line.split()[:2]
        return what, os.path.basename(name).replace(".log", "")

    def send(self, name, text):
        try:
            fd = os.open("%s/%s.in" % (self.dir, name), os.O_WRONLY | os.O_NONBLOCK)
        except OSError:
            return
        os.write(fd, (text + "\n").encode())
        os.close(fd)

    def start(self, parent, lines, end):
        """Plays lines in a copy of parent, which stops at step end as a new snapshot."""
        self.n += 1
        name = "s%d" % self.n
        path = "%s/%s" % (self.dir, name)
        open(path + ".txt", "w").write("\n".join(lines + ["@%d fork %s" % (end, name)]) + "\n")
        self.send(parent, "T %s.txt %s.log" % (path, path))
        return name

    def log(self, name):
        try:
            return open("%s/%s.log" % (self.dir, name), errors="replace").read()
        except OSError:
            return ""

    def drop(self, name):
        self.send(name, "Q")
        for e in (".txt", ".log"):
            try:
                os.remove("%s/%s%s" % (self.dir, name, e))
            except OSError:
                pass

    def many(self, parent, tries):
        """tries: [(lines, end)] - all from one snapshot, two at a time. -> [(name, alive, log)]"""
        names, todo, state = [], list(tries), {}
        running = 0
        while todo or running:
            while todo and running < 2:
                names.append(self.start(parent, *todo.pop(0)))
                running += 1
            what, name = self.answer()
            if what == "timeout":
                break
            if name in names and name not in state:
                state[name] = what == "ready"
                running -= 1
        return [(n, state.get(n, False), self.log(n)) for n in names]

    def close(self):
        try:
            os.killpg(self.proc.pid, signal.SIGKILL)
        except OSError:
            pass


class Route:
    def __init__(self, path):
        self.file = path
        self.name = os.path.basename(path)[:-4]
        self.text = open(path).read().split("\n")
        self.head, self.cmds, self.notes, note = [], [], [], []
        for l in self.text:
            if l.startswith("@"):
                if note and self.cmds:
                    self.notes.append((step_of(l), note))
                elif note:
                    self.head += note
                note = []
                self.cmds.append(l)
            elif l.startswith("#"):
                note.append(l)
            elif l.strip():
                self.head += note + [l]
                note = []
        self.level = int(next(l for l in self.head if l.startswith("level ")).split()[1])
        self.keys = []                                  # (step, "down"/"up"/"tap", rest)
        for l in self.cmds:
            s, c = l[1:].split(None, 1)
            if c.split()[0] in ("down", "up", "tap"):
                self.keys.append((int(s),) + tuple(c.split(None, 1)))
        self.key_steps = [k[0] for k in self.keys]
        self.path = []                                  # (step, x, y, state)
        p = path[:-4] + ".path"
        if os.path.exists(p):
            for l in open(p):
                if l[0] != "#":
                    a = l.split()
                    self.path.append((int(a[0]), float(a[1]), float(a[2]), int(a[3])))
        self.path_steps = [p[0] for p in self.path]

    def held(self, step):
        """Keys the route holds down at a step (taps not counted)."""
        h = set()
        for s, w, k in self.keys:
            if s > step:
                break
            if w == "down":
                h.add(k)
            elif w == "up":
                h.discard(k)
        return frozenset(h)

    def boss_step(self):
        """The step of the jump into the boss' room (the last warp) or None."""
        if self.level not in BOSSES:
            return None
        warp = None
        for a, b in zip(self.path, self.path[1:]):
            if abs(a[1] - b[1]) + abs(a[2] - b[2]) > 1000:
                warp = b[0]
        return warp


def write_path(path, ss):
    o = ["# Where Claw was on the last good run, for scripts/routes.py: step x y state"]
    last = None
    for s in ss:
        if last is None or s.step >= last + 6:
            o.append("%d %.0f %.0f %d" % (s.step, s.x, s.y, s.st))
            last = s.step
    open(path, "w").write("\n".join(o) + "\n")


class Node:
    def __init__(self, name, parent, lines, step, keys, x, y, st, inv, at, off):
        self.name, self.parent, self.lines, self.step, self.keys = name, parent, lines, step, keys
        self.x, self.y, self.st, self.inv = x, y, st, inv
        self.at, self.off = at, off                      # the step of the path he is at, px from it
        self.visits = self.busy = self.air = 0
        self.cell = None

    def worth(self):
        """How far along the path, less for being off it (a pit beside it) and for the tries already made."""
        return self.at - 1.5 * self.off - 4 * max(0, self.off - 45) - 30 * math.sqrt(self.visits)

    def script(self):
        n, parts = self, []
        while n:
            parts.append(n.lines)
            n = n.parent
        return [l for p in reversed(parts) for l in p]


class Fixer:
    phase = 0
    armed = False
    root = None

    START = 60

    def __init__(self, game, route, budget, seed, say, keep=""):
        self.keep = keep
        self.r, self.game, self.budget, self.say = route, game, budget, say
        self.rng = random.Random(seed)
        self.first = [l for l in route.head if not l.startswith("#")]
        self.base = self.first + ["@20 cmd godhits", "@40 cmd invulnerable", "@50 log 50"]
        self.boss = route.boss_step()
        self.end = self.boss or route.path[-1][0]

    def write_keep(self, n):
        o = self.base + n.script() + ["# at %d %d %.0f %.0f %d %d %s" % (n.step, n.at, n.x, n.y, n.st, n.inv, ",".join(sorted(n.keys)))]
        open(self.keep, "w").write("\n".join(o) + "\n")

    def go_on(self, name):
        """Start where "keep" of an earlier try ended."""
        ls = open(name).read().strip().split("\n")
        self.base = [l for l in ls if l[0] != "#"]
        a = ls[-1].split(None, 8)[2:]
        self.root = Node("root", None, [], int(a[0]), frozenset(k for k in (a[6].split(",") if len(a) > 6 else []) if k),
                         float(a[2]), float(a[3]), int(a[4]), int(a[5]), int(a[1]), 0)

    # -- along the path ---------------------------------------------------------------

    def locate(self, x, y, st, about, low, high):
        """The step of the path (from low to high, nearest to about) Claw's place fits best."""
        P, S = self.r.path, self.r.path_steps
        best = None
        for i in range(bisect.bisect_left(S, low), bisect.bisect_right(S, high)):
            s, px, py, pst = P[i]
            d = math.hypot(px - x, py - y)
            if (pst == ROPE) != (st == ROPE):
                d += 60
            if (pst == CLIMB) != (st == CLIMB):
                d += 20
            cost = max(0, d - 8) + abs(s - about) * 0.12
            if best is None or cost < best[0]:
                best = (cost, s, d)
        return (best[1], best[2]) if best else (low, 1e9)

    def change(self, step, keys, new):
        return ["@%d up %s" % (step, k) for k in sorted(keys - new)] + ["@%d down %s" % (step, k) for k in sorted(new - keys)]

    def as_route(self, n, length, jitter, skip):
        """The route's keys from the node's place on the path."""
        s0, at = n.step + 1, n.at + skip
        held = self.r.held(at)
        o = [(s0, l.split(None, 1)[1]) for l in self.change(s0, n.keys, held)]
        keys = set(held)
        i = bisect.bisect_right(self.r.key_steps, at)
        whole = self.rng.randint(-jitter, jitter) if jitter else 0
        prev = s0
        while i < len(self.r.keys) and self.r.keys[i][0] <= at + length:
            s, w, k = self.r.keys[i]
            i += 1
            t = s0 + s - at + whole
            if jitter and self.rng.random() < 0.4:
                t += self.rng.randint(-jitter, jitter)
            t = max(prev, t)
            prev = t
            o.append((t, "%s %s" % (w, k)))
            keys.add(k) if w == "down" else keys.discard(k) if w == "up" else None
        return o, max(n.step + length, prev + 1), frozenset(keys)

    def own(self, n):
        """Keys of our own, towards where the path goes next."""
        i = min(bisect.bisect_left(self.r.path_steps, n.at + 60), len(self.r.path) - 1)
        ahead = "Right" if self.r.path[i][1] >= n.x else "Left"
        back = "Left" if ahead == "Right" else "Right"
        rng, s = self.rng, n.step + 1
        if n.st == ROPE:
            new = frozenset(rng.choice([(ahead,), (ahead,), (back,), (), ()]))
            o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, new)]
            if new:
                o.append((s + 1, "tap Space 400"))
            return o, n.step + rng.choice([8, 16, 30, 45]), new
        if n.st == CLIMB:
            new = rng.choice([("Up",)] * 3 + [("Down",)] * 2 + [(ahead,), (back,), (ahead, "Up")])
        else:
            new = rng.choice([(ahead,)] * 6 + [(back,)] * 3 + [()] * 2 + [("Down",), ("Up",), (ahead, "Up"), (back, "Up")])
        new = frozenset(new)
        o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, new)]
        long = rng.choice([10, 18, 28, 40, 55, 75])
        jump, when = rng.choice([0, 0, 90, 180, 400, 400, 400]), rng.choice([1, 1, 6, 14])
        if jump and when < long:
            o.append((s + when, "tap Space %d" % jump))
        return o, n.step + long, new

    def attempt(self, n):
        v = n.visits
        if v == 0:
            o, e, k = self.as_route(n, 110, 0, 0)
        elif v < 4:
            o, e, k = self.as_route(n, self.rng.choice([30, 60, 90]), 3, 0)
        elif self.rng.random() < 0.55:
            o, e, k = self.as_route(n, self.rng.choice([20, 40, 60, 90, 130]), self.rng.choice([2, 5, 9, 16]),
                                    self.rng.choice([0, 0, 0, -20, -8, 8, 20, 45]))
        else:
            o, e, k = self.own(n)
        inv = n.inv
        if n.step + 1 - inv > INVULNERABLE_EVERY:
            inv = n.step + 1
            o.insert(0, (inv, "cmd invulnerable"))
        o.sort(key=lambda q: q[0])
        return ["@%d %s" % q for q in o], e, k, inv

    def walk(self, snap, root):
        """Along the path to the boss' warp or the end of the level. -> (node, finished) or None"""
        t0 = said = time.time()
        alive, cells, running, best, tries = [root], {}, {}, root, 0
        ahead, since = 0, t0
        while time.time() - since < self.budget:
            if best.at > ahead + 30:
                ahead, since = best.at, time.time()
            while len(running) < 2:
                free = [n for n in alive if n.busy < 2]
                if self.rng.random() < 0.25:
                    free = self.rng.sample(free, min(len(free), 8))
                n = max(free, key=lambda n: n.worth() + self.rng.random() * 25)
                lines, end, keys, inv = self.attempt(n)
                n.visits += 1
                n.busy += 1
                running[snap.start(n.name, lines, end)] = (n, lines, end, keys, inv)
            what, name = snap.answer()
            if what == "timeout":
                self.say("   the game does not answer")
                return None
            if name not in running:
                continue
            p, lines, end, keys, inv = running.pop(name)
            p.busy -= 1
            tries += 1
            log = snap.log(name)
            ss = samples(log)
            if DONE in log.lower() and not self.boss:
                n = Node(name, p, lines, end, keys, 0, 0, 0, inv, self.end, 0)
                return n, True
            if what != "ready" or not ss or "no claw" in log or any(s.hp <= 0 or "death" in s.anim for s in ss):
                snap.drop(name)
                continue
            q = ss[-1]
            at, off = self.locate(q.x, q.y, q.st, p.at + end - p.step, p.at - 150, p.at + (end - p.step) * 2 + 150)
            n = Node(name, p, lines, end, keys, q.x, q.y, q.st, inv, at, off)
            if self.boss and at >= self.boss and off < 200:
                return n, False
            cell = (at // 12, int(q.x // 24), int(q.y // 24), q.st in (CLIMB, ROPE), (end // 10) % 6 if q.st == ROPE else 0)
            if self.phase:                              # (pegs that come and go: when he is there matters)
                cell += (end % self.phase // 32,)
            if off > 170 or cells.get(cell, 0) >= 2:
                snap.drop(name)
                continue
            cells[cell] = cells.get(cell, 0) + 1
            n.cell = cell
            alive.append(n)
            if n.worth() > best.at - 1.5 * best.off and n.off < 45:
                best = n
            if len(alive) > (120 if self.phase else 60):
                for z in sorted((z for z in alive if not z.busy), key=Node.worth)[:20]:
                    alive.remove(z)
                    if z.cell in cells:
                        cells[z.cell] -= 1
                    snap.drop(z.name)
            if time.time() - said > 20:
                said = time.time()
                self.say("   %3.0f s: step %d of %d, %d tries" % (said - t0, best.at, self.end, tries))
        self.say("   stuck at step %d of %d (x %.0f, y %.0f)" % (best.at, self.end, best.x, best.y))
        if self.keep:
            self.write_keep(best)
        return None

    # -- the boss -----------------------------------------------------------------------

    def fight(self, snap, n):
        """From the boss' room to the gem. -> the last node or None"""
        boss = BOSSES[self.r.level]
        t0, rng = time.time(), self.rng
        # his speech: Claw does not listen to the keys until it ends
        s = n.step + 1
        lines = ["@%d %s" % (s, l.split(None, 1)[1]) for l in self.change(s, n.keys, frozenset())]
        probe = lines + ["@%d tap %s 60" % (s + 60 + i * 20, "Left" if i % 2 else "Right") for i in range(90)]
        name, ok, log = snap.many(n.name, [(probe, s + 1900)])[0]
        ss = [q for q in samples(log) if q.step > s + 60]
        snap.drop(name)
        ready = next((b.step for a, b in zip(ss, ss[1:]) if b.anim == "walk" and 0.5 < abs(a.x - b.x) < 50), None)
        if ready is None:
            self.say("   the fight does not start")
            return None
        lines += ["@%d cmd invulnerable" % (ready - 4), "@%d watch %s 50 3000" % (ready - 3, boss)]
        name, ok, log = snap.many(n.name, [(lines, ready)])[0]
        if not ok:
            return None
        ss = samples(log)
        cur = Node(name, n, lines, ready, frozenset(), ss[-1].x, ss[-1].y, 1, ready - 4, 0, 0)
        cur.boss = self.seen(log, boss)
        if not cur.boss:
            self.say("   no boss in the log")
            return None
        hp0 = hp = int(cur.boss[5])
        if boss == "Gabriel":
            cur = self.gabriel(snap, cur)
            return self.gem(snap, cur) if cur else None
        if boss == "Aquatis":
            cur = self.aquatis(snap, cur)
            return self.gem(snap, cur) if cur else None
        if boss == "Omar":
            cur = self.omar(snap, cur)
            return self.gem(snap, cur) if cur else None
        if boss == "Marrow":
            cur = self.crowd(snap, cur, self.swords, 60, 12)
            return self.gem(snap, cur) if cur else None
        dull = 0
        while hp > 0:
            if time.time() - t0 > self.budget:
                self.say("   the boss still has %d of %d" % (hp, hp0))
                return None
            res = []
            tries = [self.blows(cur) for _ in range(14)]
            for (lines, end, inv), (name, ok, log) in zip(tries, snap.many(cur.name, [(t[0], t[1]) for t in tries])):
                ss = samples(log)
                b = self.seen(log, boss)
                if not ok or not ss or not b or any(q.hp <= 0 or "death" in q.anim for q in ss):
                    snap.drop(name)
                    continue
                q = ss[-1]
                far = abs(float(b[2]) - q.x) + abs(float(b[3]) - q.y)
                cost = int(b[5]) + far / 40 + (end - cur.step) / 40 + (rng.random() * 12 * dull)
                res.append((cost, name, lines, end, inv, q, b))
            if not res:
                dull += 1
                continue
            res.sort(key=lambda r: r[0])
            for r in res[1:]:
                snap.drop(r[1])
            _, name, lines, end, inv, q, b = res[0]
            new = Node(name, cur, lines, end, frozenset(), q.x, q.y, q.st, inv, 0, 0)
            new.boss = b
            snap.drop(cur.name)
            dull = 0 if int(b[5]) < hp else min(dull + 1, 6)
            if int(b[5]) // 40 != hp // 40:
                self.say("   boss %d of %d, step %d" % (int(b[5]), hp0, end))
            hp, cur = int(b[5]), new
        return self.gem(snap, cur)

    @staticmethod
    def seen(log, boss):
        """The boss' last watch line (not his projectiles', which have his name too)."""
        last = None
        for m in BOSS_RE.finditer(log):
            if m[1].endswith(boss):
                last = m
        return last

    def gabriel(self, snap, cur):
        """The sword does nothing to him: Claw's blow in a jump hits the button up on the mast, which turns the cannon
        up, and Gabriel's own order to fire then costs him 20. Five times."""
        guide = Finder(self.game, self.r.level, [], self.budget, self.rng.random(), self.say)
        guide.look()
        guide.strike = True
        button = next((q[1], q[2]) for q in guide.map.objects if "GabrielButton" in q[0])

        def turned(log):
            seen = re.findall(r"GabrielCannon#\d+ pos=\S+ .*anim=(\S*)", log)
            return bool(seen) and seen[-1] == CANNON_UP

        hp = int(cur.boss[5])
        t0 = time.time()
        while hp > 0:
            if time.time() - t0 > 4 * self.budget:
                self.say("   the boss still has %d" % hp)
                return None
            got = guide.seek(snap, cur, button, False, turned)
            if not got:
                return None
            cur = got[0]
            # he fires when he likes: Claw keeps still (hit or not) till it has struck him
            for _ in range(40):
                s = cur.step + 1
                lines = ["@%d %s" % (s, l.split(None, 1)[1]) for l in self.change(s, cur.keys, frozenset())]
                inv = cur.inv
                if s - inv > INVULNERABLE_EVERY - 100:
                    lines.append("@%d cmd invulnerable" % s)
                    inv = s
                name, ok, log = snap.many(cur.name, [(lines, s + 60)])[0]
                b, ss = self.seen(log, "Gabriel"), samples(log)
                if not ok or not b or not ss or ss[-1].hp <= 0:
                    self.say("   Claw fell while waiting for the shot")
                    return None
                q = ss[-1]
                old, cur = cur, Node(name, cur, lines, s + 60, frozenset(), q.x, q.y, q.st, inv, 0, 0)
                cur.air = q.air
                snap.drop(old.name)
                if int(b[5]) < hp:
                    break
            if int(b[5]) >= hp:
                self.say("   Gabriel does not fire")
                return None
            hp = int(b[5])
            self.say("   Gabriel has %d, step %d" % (hp, cur.step))
        cur.boss = b
        return cur

    DYNAMITE = 37250            # where it lies in Aquatis' cave (it comes back after 4 s)

    def aquatis(self, snap, cur):
        """The sword does nothing to him either: dynamite at the crack in the wall behind him, an earthquake, and an
        icicle falls on his head (20 of 100). Claw first picks up some more dynamite, then many ways are followed
        at once: the good place to throw from is behind him, in the hole with the crack."""
        rng, t0 = self.rng, time.time()
        # under the dynamite to a few px (else he jumps past it), then a jump each time it is back
        for _ in range(8):
            if abs(self.DYNAMITE - cur.x) < 8:
                break
            s, side = cur.step + 1, "Right" if self.DYNAMITE > cur.x else "Left"
            end = s + max(1, int(abs(self.DYNAMITE - cur.x) / 3.6))
            lines = ["@%d down %s" % (s, side), "@%d up %s" % (end, side)]
            name, ok, log = snap.many(cur.name, [(lines, end + 10)])[0]
            ss = samples(log)
            if not ok or not ss:
                return None
            old, cur = cur, Node(name, cur, lines, end + 10, frozenset(), ss[-1].x, ss[-1].y, 1, cur.inv, 0, 0)
            snap.drop(old.name)
        s = cur.step + 1
        end = s + 5 * 270
        o = [(s, "cmd invulnerable")] + [(s + 2 + i * 270, "tap Space 330") for i in range(5)]
        o += [(end, "tap Left Shift 60"), (end + 12, "tap Left Shift 60")]      # pistol -> magic -> dynamite
        lines = ["@%d %s" % q for q in o]
        name, ok, log = snap.many(cur.name, [(lines, end + 24)])[0]
        ss, b = samples(log), self.seen(log, "Aquatis")
        if not ok or not ss or not b:
            self.say("   no dynamite")
            return None
        first = Node(name, cur, lines, end + 24, frozenset(), ss[-1].x, ss[-1].y, 1, s, 0, 0)
        first.boss = b

        def moves(n):
            t, o = n.step + 1, []
            inv = n.inv
            if t - inv > INVULNERABLE_EVERY:
                o.append((t, "cmd invulnerable"))
                inv = t
            to = "Right" if float(n.boss[2]) > n.x else "Left"
            back = "Left" if to == "Right" else "Right"
            a = rng.random()
            if a < 0.45:
                ms = rng.choice([50, 130, 230, 330, 470, 600, 750, 1000])
                o += [(t, "down " + to), (t + 2, "up " + to), (t + 3, "tap Left Alt %d" % ms)]
                return o, t + 4 + ms * 60 // 1000 + rng.choice([10, 40, 90]), inv
            if a < 0.60:
                w = rng.choice([4, 8, 16, 30, 50])
                return o + [(t, "down " + to), (t + w, "up " + to)], t + w + 1, inv
            if a < 0.82:
                w, d = rng.choice([25, 40, 60]), to if rng.random() < 0.8 else back
                return o + [(t, "down " + d), (t + 1, "tap Space %d" % rng.choice([130, 270, 400])), (t + w, "up " + d)], t + w + 1, inv
            if a < 0.88:
                w = rng.choice([10, 30])
                return o + [(t, "down " + back), (t + w, "up " + back)], t + w + 1, inv
            return o, t + rng.choice([10, 30, 60, 100]), inv

        return self.crowd(snap, first, moves, 250, 60)

    def omar(self, snap, cur):
        """Behind the ring of fire only the ice sword hurts him, behind the one of ice the fire sword: four times,
        a new sword from its side of the cave for each. Then he flies up to the ledge over the lift: four blows."""
        guide = Finder(self.game, self.r.level, [], min(self.budget, 120), self.rng.random(), self.say)
        guide.look()
        swords = [next((q[1], q[2]) for q in guide.map.objects if w in q[0] and q[1] > 39000) for w in ("ICESWORD", "FIRESWORD")]

        def settle(long):
            """Let go of the keys, wait till he has flown to his other place."""
            nonlocal cur
            for _ in range(8):
                s, inv = cur.step + 1, cur.inv
                stop = ["@%d %s" % (s, l.split(None, 1)[1]) for l in self.change(s, cur.keys, frozenset())]
                if s - inv > INVULNERABLE_EVERY - long and not guide.armed:
                    stop.append("@%d cmd invulnerable" % s)
                    inv = s
                # still, or out of the way of the hands of lava
                ways = [[]] + [["down " + k, "up " + k, w] for w in (15, 30, 50) for k in ("Left", "Right")] + [["jump"]]
                tries = []
                for w in ways:
                    o = ["@%d tap Space 300" % (s + 2)] if w == ["jump"] else ["@%d %s" % (s + 1, w[0]), "@%d %s" % (s + 1 + min(w[2], long - 5), w[1])] if w else []
                    tries.append((stop + o, s + long))
                found = None
                for (lines, end), (name, ok, log) in zip(tries, snap.many(cur.name, tries)):
                    b, ss = self.seen(log, "Omar"), samples(log)
                    if found or not ok or not b or not ss or any(q.hp <= 0 or "death" in q.anim for q in ss) or ss[-1].air:
                        snap.drop(name)
                        continue
                    q = ss[-1]
                    found = Node(name, cur, lines, end, frozenset(), q.x, q.y, q.st, inv, 0, 0)
                    found.air, found.boss = q.air, b
                    there = re.findall(r"Omar#\d+ pos=([-\d.]+),([-\d.]+)", log)
                if not found:
                    self.say("   Omar or Claw is gone, step %d (x %.0f, y %.0f)" % (cur.step, cur.x, cur.y))
                    self.last = cur
                    return False
                snap.drop(cur.name)
                cur = found
                if len(there) > 3 and there[-1] == there[-4]:
                    return True
            return True

        def rests(log):
            ss = samples(log)[-4:]
            return len(ss) == 4 and not any(q.air for q in ss) and max(q.y for q in ss) - min(q.y for q in ss) < 0.5

        if not settle(60):
            return None
        for blow in range(8):
            ring = blow < 4
            for again in range(3):
                if ring:
                    x, y = swords[blow % 2]
                    guide.strike = guide.armed = False
                    got = guide.seek(snap, cur, (x, y), False,
                                     lambda log: any(abs(q.x - x) < 32 and abs(q.y - y) < 60 for q in samples(log)) and rests(log))
                    if not got:
                        return None
                    boss, cur, guide.armed = cur.boss, got[0], True    # (no waiting: the pegs there come and go)
                    cur.boss = boss
                    self.say("   the %s sword, step %d" % (("ice", "fire")[blow % 2], cur.step))
                hp, guide.strike = cur.boss[5], True

                def struck(log):
                    b = self.seen(log, "Omar")
                    return bool(b) and b[5] != hp and rests(log)      # (over the lava: when he has landed)

                got = guide.seek(snap, cur, (float(cur.boss[2]), float(cur.boss[3])), False, struck)
                if got:
                    break
            if not got:
                return None
            cur, guide.armed = got[0], False
            if blow == 7:
                self.say("   Omar falls, step %d" % cur.step)
                s = cur.step + 1                             # (no key held on the way to the gem)
                lines = ["@%d %s" % (s, l.split(None, 1)[1]) for l in self.change(s, cur.keys, frozenset())]
                name, ok, log = snap.many(cur.name, [(lines, s + 20)])[0]
                ss = samples(log)
                if not ok or not ss:
                    return None
                return Node(name, cur, lines, s + 20, frozenset(), ss[-1].x, ss[-1].y, ss[-1].st, cur.inv, 0, 0)
            if not settle(60):
                return None
            self.say("   blow %d: Omar has %s at %s,%s, step %d" % ((blow + 1,) + (cur.boss[5], cur.boss[2], cur.boss[3], cur.step)))

    def swords(self, n):
        """A few keys of a fight with the sword: closer, blows, jumps, a step back, a wait."""
        rng, t, o, inv = self.rng, n.step + 1, [], n.inv
        if t - inv > INVULNERABLE_EVERY:
            o.append((t, "cmd invulnerable"))
            inv = t
        to = "Right" if float(n.boss[2]) > n.x else "Left"
        back = "Left" if to == "Right" else "Right"
        a = rng.random()
        if a < 0.2:
            w = rng.choice([4, 8, 16, 30, 50])
            return o + [(t, "down " + to), (t + w, "up " + to)], t + w + 1, inv
        if a < 0.55:
            w, k, gap = rng.choice([0, 2, 5, 10, 20]), rng.choice([1, 1, 2, 3]), rng.choice([14, 20, 25])
            if w:
                o += [(t, "down " + to), (t + w, "up " + to)]
            return o + [(t + w + i * gap, "tap Left Ctrl 80") for i in range(k)], t + w + k * gap, inv
        if a < 0.8:
            w, hit = rng.choice([14, 24, 36, 50]), rng.random() < 0.6
            o += [(t, "down " + to), (t + 1, "tap Space %d" % rng.choice([110, 250, 400]))]
            if hit:
                o.append((t + rng.randint(4, w - 1), "tap Left Ctrl 80"))
            return sorted(o + [(t + w, "up " + to)], key=lambda q: q[0]), t + w + rng.choice([1, 12]), inv
        if a < 0.84:
            return o + [(t, "down Down"), (t + 8, "tap Left Ctrl 80"), (t + 24, "up Down")], t + 25, inv
        if a < 0.92:
            w = rng.choice([10, 30])
            return o + [(t, "down " + back), (t + w, "up " + back)], t + w + 1, inv
        return o, t + rng.choice([10, 30, 60, 100]), inv

    def crowd(self, snap, first, moves, reach, hurry):
        """A fight followed along many ways at once; on from those with the boss weaker and Claw "reach" px from him."""
        rng, foe = self.rng, BOSSES[self.r.level]

        weight = 40 if foe == "Aquatis" else 20

        def rank(n):
            return int(n.boss[5]) * weight + n.step / hurry + abs(abs(n.x - float(n.boss[2])) - reach) / 12 + abs(n.y - float(n.boss[3])) / 12 + n.visits * 4

        alive, cells, running, best, hp = [first], {}, {}, first, int(first.boss[5])
        since = time.time()
        while hp > 0:
            if time.time() - since > self.budget:
                self.say("   %s still has %d" % (foe, hp))
                if self.keep:
                    self.write_keep(best)
                return None
            while len(running) < 2:
                n = rng.choice(sorted(alive, key=rank)[:12]) if rng.random() < 0.85 else rng.choice(alive)
                o, end, inv = moves(n)
                lines = ["@%d %s" % q for q in o]
                n.visits += 1
                n.busy += 1
                running[snap.start(n.name, lines, end)] = (n, lines, end, inv)
            what, name = snap.answer()
            if what == "timeout":
                self.say("   the game does not answer")
                return None
            if name not in running:
                continue
            p, lines, end, inv = running.pop(name)
            p.busy -= 1
            log = snap.log(name)
            ss, b = samples(log), self.seen(log, foe)
            if what != "ready" or not ss or any(q.hp <= 0 or "death" in q.anim for q in ss):
                snap.drop(name)
                continue
            q, b = ss[-1], b or p.boss
            n = Node(name, p, lines, end, frozenset(), q.x, q.y, q.st, inv, 0, 0)
            n.boss = b
            cell = (int(b[5]), end // 60, int(q.x // 80))
            if cells.get(cell, 0) >= 3 and int(b[5]) >= hp:
                snap.drop(name)
                continue
            cells[cell] = cells.get(cell, 0) + 1
            alive.append(n)
            if int(b[5]) < hp:
                hp, best, since = int(b[5]), n, time.time()
                self.say("   %s has %d, step %d, x %.0f" % (foe, hp, end, q.x))
            if len(alive) > 150:
                for z in sorted((z for z in alive if not z.busy and z is not best), key=rank)[-40:]:
                    alive.remove(z)
                    snap.drop(z.name)
        while running:                          # (their answers would mix with the gem's)
            what, name = snap.answer()
            if what == "timeout":
                break
            if running.pop(name, None):
                snap.drop(name)
        for z in alive:
            if z is not best:
                snap.drop(z.name)
        return best

    def blows(self, n):
        rng, s = self.rng, n.step + 1
        side = "Right" if float(n.boss[2]) > n.x else "Left"
        back = "Left" if side == "Right" else "Right"
        o, t, end = [], s, s + rng.choice([60, 90, 120])
        inv = n.inv
        if s - inv > INVULNERABLE_EVERY - 120:
            o.append((s, "cmd invulnerable"))
            inv = s
        while t < end - 30:
            a = rng.random()
            if a < 0.4:
                w = rng.randint(5, 40)
                o += [(t, "down " + side), (t + w, "up " + side)]
                t += w + 2
            elif a < 0.78:
                for _ in range(rng.randint(1, 3)):
                    o.append((t, "tap Left Ctrl 80"))
                    t += 24
            elif a < 0.9:
                w = rng.randint(10, 35)
                o += [(t, "tap Space %d" % rng.choice([150, 300, 400])), (t + 1, "down " + side), (t + w, "up " + side)]
                t += w + 5
            else:
                w = rng.randint(5, 25)
                o += [(t, "down " + back), (t + w, "up " + back)]
                t += w + 2
        end = max([end] + [q[0] + 8 for q in o])
        return ["@%d %s" % q for q in sorted(o, key=lambda q: q[0])], end, inv

    def gem(self, snap, cur):
        """The gem flies to its place and hangs there."""
        t0 = time.time()
        s = cur.step + 1
        for wait in (240, 480, 900):
            name, ok, log = snap.many(cur.name, [(["@%d watch %s 100 100000" % (s + wait - 1, g) for g in ("GEM", "Gem")], s + wait)])[0]
            where = GEM_RE.findall(log)
            if where or DONE in log.lower():
                break
            self.say("   no gem yet (%d steps, %s): %s" % (wait, "alive" if ok else "ended", log.strip().split("\n")[-1][:150]))
        if DONE in log.lower():
            return Node(name, cur, [], s + wait, frozenset(), 0, 0, 0, cur.inv, 0, 0)
        if not ok or not where:
            self.say("   no gem")
            self.last = cur
            return None
        gx, gy = map(float, where[-1])
        q = samples(log)[-1]
        self.say("   boss beaten, gem at %.0f,%.0f" % (gx, gy))
        alive = [Node(name, cur, [], s + wait, frozenset(), q.x, q.y, q.st, cur.inv, 0, math.hypot(q.x - gx, q.y - gy))]
        cells = set()
        while time.time() - t0 < self.budget:
            n = min(alive, key=lambda n: n.off + 25 * n.visits + self.rng.random() * 40)
            n.visits += 1
            tries = []
            for _ in range(6):
                s, side = n.step + 1, "Right" if gx > n.x else "Left"
                if self.rng.random() < 0.3:
                    side = "Left" if side == "Right" else "Right"
                w, j = self.rng.randint(8, 70), self.rng.randint(1, 60)
                o = [(s, "down " + side), (s + w, "up " + side)] + ([(s + j, "tap Space 400")] if self.rng.random() < 0.85 else [])
                tries.append((["@%d %s" % k for k in sorted(o, key=lambda k: k[0])], s + max(w, j) + self.rng.choice([30, 60])))
            for (lines, end), (name, ok, log) in zip(tries, snap.many(n.name, tries)):
                if DONE in log.lower():
                    return Node(name, n, lines, end, frozenset(), 0, 0, 0, n.inv, 0, 0)
                ss = samples(log)
                if not ss or any(q.hp <= 0 or "death" in q.anim for q in ss):
                    snap.drop(name)
                    continue
                q = ss[-1]
                cell = (int(q.x // 30), int(q.y // 30))
                if not ok:
                    # (at the gem the picture stops: play it on)
                    continue
                if q.air or cell in cells:
                    snap.drop(name)
                    continue
                cells.add(cell)
                alive.append(Node(name, n, lines, end, frozenset(), q.x, q.y, q.st, n.inv, 0, math.hypot(q.x - gx, q.y - gy)))
        self.last = alive[0]
        self.say("   the gem was not reached")
        return None

    def run(self):
        root = self.root or Node("root", None, [], self.START, frozenset(), self.r.path[0][1], self.r.path[0][2], 1, 40, self.START, 0)
        snap = Snapshots(self.game, self.base, root.step)
        try:
            got = self.walk(snap, root)
            if not got:
                return None
            n, finished = got
            if not finished:
                self.say("   at the boss, step %d" % n.step)
                if self.keep:
                    self.write_keep(n)
                n = self.fight(snap, n)
                if not n and self.keep and getattr(self, "last", None):
                    open(self.keep, "w").write("\n".join(self.base + self.last.script()) + "\n")
                if not n:
                    return None
            marks, m = [], n
            while m:
                marks.append((m.at, m.step))
                m = m.parent
            return self.base + n.script(), n.step, sorted(k for k in marks if k[0])
        finally:
            snap.close()
            for f in glob.glob(snap.dir + "/*"):
                os.remove(f)
            os.rmdir(snap.dir)


def with_notes(route, lines, end, marks):
    """The new keys with the route's own comments, where Claw is at the same place of the path."""
    o = [l for l in route.head if l.startswith("#")] + [l for l in lines if not l.startswith("@")]
    notes = []
    for s, text in route.notes:
        new = next((step for at, step in marks if at >= s), None)
        if new is not None:
            notes.append((new, text))
    for l in [l for l in lines if l.startswith("@")] + ["@%d quit" % end]:
        while notes and step_of(l) >= notes[0][0]:
            o += [""] + notes.pop(0)[1]
        o.append(l)
    return "\n".join(o) + "\n"


CELL = 32
FEET = 64                    # px from Claw's middle down to his soles
JUMP, SPRING, BLOWER = 150, 320, 520     # px up
SPRINGS = {9: 450, 12: 450, 13: 450}           # (some levels' springs throw higher)


def fall_steps(h):
    """Logic steps to fall h px."""
    return math.sqrt(max(h, 0) / 0.3125) if h < 225 else 27 + (h - 225) / 16.7


class Map:
    """The level's map (Autoplay's "map" and "list") as a net of the places he can stand on or hold
    on to, joined where he can walk, climb, jump or fall from one to the other."""

    def __init__(self, dump, objects, level=0, lifts=()):
        self.objects = objects                           # [(name, x, y)]
        self.solid, self.stand, self.hold, self.throw = set(), {}, {}, {}
        self.moving = set()                              # where lifts pass
        water = {}
        lines = [l.split() for l in open(dump)]
        lifts = [w for w in (tuple(map(float, p[1:7])) for p in lines if p[0] == "lift")
                 if 8 < w[3] - w[2] + w[5] - w[4] < 8000] + list(lifts)
        for p in lines:
            if p[0] == "lift":
                continue
            kind, b = int(p[1]), list(map(float, p[2:6]))
            cols = range(int((b[0] + 4) // CELL), int((b[2] - 4) // CELL) + 1)
            name = p[6] if len(p) > 6 else ""
            if p[0] == "tile":
                if kind == 1:
                    for x in range(int((b[0] + 6) // CELL), int((b[2] - 6) // CELL) + 1):
                        for y in range(int((b[1] + 6) // CELL), int((b[3] - 6) // CELL) + 1):
                            self.solid.add((x, y))
                if kind != 3:
                    self.floor(cols, b[1])
                else:
                    water.update((x, b[1]) for x in cols)
            elif kind == 4:
                for y in range(int((b[1] - 30) // CELL), int(b[3] // CELL) + 1):
                    self.hold[(int((b[0] + b[2]) / 2 // CELL), y)] = "ladder"
            elif kind in (1, 2, 3) and not any(w in name for w in ("Sound", "Vent", "Cannon", "Spike")):
                far = 6 if "Elevator" in name else 0         # (a lift goes to and fro)
                way = next((w for w in lifts if far and abs(w[0] - (b[0] + b[2]) / 2) < 6 and abs(w[1] - (b[1] + b[3]) / 2) < 6), None)
                if way:                                      # (seen on its way: that and no more)
                    _, _, x0, x1, y0, y1 = way
                    over = range(int((b[0] + x0 + 4) // CELL), int((b[2] + x1 - 4) // CELL) + 1)
                    for r in range(int(y0 // CELL), int(-(-y1 // CELL)) + 1):
                        top = b[1] + min(max(r * CELL, y0), y1)
                        self.floor(over, top)
                        self.moving.update((x, int(top // CELL)) for x in over)
                    continue
                self.floor(cols, b[1])
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)) if far else ():
                    for k in range(far + 1):             # (along one line, as far as the walls let it)
                        over = [(x + dx * k, int((b[1] + dy * k * CELL) // CELL)) for x in cols]
                        if any(c in self.solid for c in over):
                            break
                        self.floor([c[0] for c in over], b[1] + dy * k * CELL)
                        self.moving.update(over)
        for name, x, y in objects:
            cx, cy = int(x // CELL), int(y // CELL)
            if any(w in name for w in ("GroundBlower", "Spring", "WaterRock")):
                for i in (-1, 0, 1):
                    for r in range(-1, 5):
                        if (cx + i, cy + r) in self.stand:
                            self.throw[(cx + i, cy + r)] = BLOWER if "Blower" in name or "WaterRock" in name else SPRINGS.get(level, SPRING)
            elif "BaseRope" in name:
                for i in range(-5, 6):
                    self.hold[(cx + i, cy + 5 - abs(i) // 3)] = "rope"
        for c in [c for c, t in self.stand.items() if any((c[0], c[1] - k) in self.solid for k in (1, 2, 3)) or 0 <= t - water.get(c[0], 1e9) < 200]:
            del self.stand[c]
        self.floors = {c for c in self.stand if c not in self.moving}
        self.columns = {}
        for (x, y), top in self.stand.items():
            self.columns.setdefault(x, []).append((top, (x, y)))
        for (x, y), kind in self.hold.items():
            self.columns.setdefault(x, []).append((y * CELL + (74 if kind == "rope" else 110), (x, y, "hold")))   # (ladders: with the arms up)
        for c in self.columns.values():
            c.sort()
        self.into = {}                                   # place -> [(from, cost)]
        for c, top in self.stand.items():
            self.leaps(c, c, top, self.throw.get(c, JUMP))
            if c in self.throw:
                self.leaps(c, c, top, JUMP)
        for (x, y), kind in self.hold.items():
            h = (x, y, "hold")
            for n in ((x, y - 1), (x, y + 1), (x - 1, y), (x + 1, y)):
                if n in self.hold:
                    self.join(h, n + ("hold",), CELL)
            self.leaps(h, (x, y), y * CELL + 80, JUMP)

    def floor(self, cols, top):
        for x in cols:
            c = (x, int(top // CELL))
            self.stand[c] = min(top, self.stand.get(c, 1e9))

    def join(self, a, b, cost):
        self.into.setdefault(b, []).append((a, cost))

    def free(self, x0, x1, y0, y1):
        """No wall on the way up from y0 at x0, along at the higher of the two, down to y1 at x1,
        and no floor on the way down."""
        high = min(y0, y1) - 1
        step = 1 if x1 >= x0 else -1
        return not (any((x0, y) in self.solid for y in range(high, y0)) or
                    any((x, high - k) in self.solid for x in range(x0, x1 + step, step) for k in (0, 1, 2)) or
                    any((x1, y) in self.solid or (x1, y) in self.floors for y in range(high, y1)))

    def leaps(self, place, cell, top, up):
        """Joins for sure what a jump reaches, and at forty times the cost what lies up to twice as far
        (a crate to climb on, a lift that comes nearer ...): the search finds out."""
        x, y = cell
        rise = up / 6.0 if up <= JUMP else up / 12.0
        for i in range(-30, 31):
            for t, to in self.columns.get(x + i, ()):
                down = t - top
                if down < -2 * max(up, 60) or down > 3000 or to == place:
                    continue
                reach = 4.5 * (rise + fall_steps(up + down)) if up + down >= 0 else 0
                sure = down >= -up and abs(i) * CELL - 40 <= reach
                if not sure and abs(i) * CELL - 40 > 2 * max(reach, 180):
                    continue
                if (abs(i) > 1 or abs(down) > 8) and not self.free(x, x + i, y, to[1]):
                    out = x + (1 if i > 0 else -1)           # (or from the very edge, out of an alcove)
                    if abs(i) < 2 or down > 0 or (out, y) in self.floors or not self.free(out, x + i, y, to[1]):
                        continue
                walk = abs(i) <= 1 and abs(down) <= 34
                cost = abs(i) * CELL + abs(down) * (0.5 if down > 0 else 1) + (0 if walk else 60)
                self.join(place, to, cost if sure else 40 * cost)

    def aim(self, x, y):
        """Lengths of the way from every place to x, y."""
        near = [(math.hypot(c[0] * CELL + 16 - x, (c[1] * CELL + 16) - (y + FEET / 2)), c)
                for c in list(self.stand) + [h + ("hold",) for h in self.hold]]
        first = [c for d, c in near if d < 150] or [min(near, key=lambda n: n[0])[1]]
        D = {c: 0.0 for c in first}
        q = [(0.0, i, c) for i, c in enumerate(first)]
        heapq.heapify(q)
        n = len(q)
        while q:
            d, _, c = heapq.heappop(q)
            if d > D[c]:
                continue
            for a, cost in self.into.get(c, ()):
                if d + cost < D.get(a, 1e18):
                    D[a] = d + cost
                    n += 1
                    heapq.heappush(q, (d + cost, n, a))
        self.D = D

    def far(self, x, y, st, air):
        cx, feet = int(x // CELL), y + FEET
        best = 1e9
        if st in (CLIMB, ROPE):
            cy = int(y // CELL)
            for i in range(-2, 3):
                for j in range(-3, 4):
                    best = min(best, self.D.get((cx + i, cy + j, "hold"), 1e9) + (abs(i) + abs(j)) * CELL)
            if best < 1e8:
                return best
        for i in range(-20, 21):
            for t, to in self.columns.get(cx + i, ()):
                down = t - feet
                if to not in self.D or down < -40 or down > 3000:
                    continue
                if not air and abs(down) > 18 and st != CLIMB:
                    continue
                if abs(i) * CELL - 30 > (4.5 * fall_steps(down) if air else 40):
                    continue
                if air and not self.free(cx, cx + i, int(feet // CELL), to[1]):
                    continue
                best = min(best, self.D[to] + abs(i) * CELL + ((0.5 * down + 60 + (400 if to in self.moving else 0)) if air else 0))
        return best


class Finder(Fixer):
    strike = False               # blows too

    def __init__(self, game, level, vias, budget, seed, say, keep="", base=None, start=60):
        self.game, self.budget, self.say, self.keep = game, budget, say, keep
        self.rng = random.Random(seed)
        self.r = type("Level", (), {"level": level})
        self.first = ["wait 2000", "level %d" % level, "waitplay"]
        self.base = base or self.first + ["@20 cmd godhits", "@40 cmd invulnerable", "@50 log 50"]
        self.start, self.vias = start, vias

    def look(self):
        with tempfile.TemporaryDirectory() as d:
            t = d + "/look.txt"
            open(t, "w").write("\n".join(self.first + ["@20 map %s/map" % d, "@21 list "] + ["@%d list Elevator" % k for k in range(40, 900, 20)] + ["@910 quit"]) + "\n")
            play(self.game, t, d + "/log", 120)
            o, seen = [], {}
            for m in re.finditer(r" list ((.*?)#\d+) pos=([-\d.]+),([-\d.]+)", open(d + "/log", errors="replace").read()):
                if m[1] not in seen:
                    o.append((m[2], float(m[3]), float(m[4])))
                seen.setdefault(m[1], []).append((float(m[3]), float(m[4])))
            lifts = []                                       # (x, y at first, how far left, right, up, down)
            for v in seen.values():
                (x, y), xs, ys = v[0], [q[0] for q in v], [q[1] for q in v]
                if max(xs) - min(xs) + max(ys) - min(ys) > 8:
                    lifts.append((x, y, min(xs) - x, max(xs) - x, min(ys) - y, max(ys) - y))
            self.map = Map(d + "/map", o, self.r.level, lifts)
        end = [q for q in o if "BOSSWARP" in q[0]] or [q for q in o if "MAPPIECE" in q[0]]
        self.room = next((q for q in o if "BossStager" in q[0]), None)
        self.has_warp = "BOSSWARP" in end[0][0]
        return end[0][1:]

    def keys_from(self, n):
        rng, s, inv = self.rng, n.step + 1, n.inv
        if n.st == ROPE:
            new = frozenset(rng.choice([("Right",), ("Left",), ("Right",), ("Left",), (), (), ()]))
            o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, new)]
            end = n.step + rng.choice([6, 13, 24, 40])
            if new or rng.random() < 0.4:
                o.append((s + 1, "tap Space 400"))
                end = n.step + rng.choice([30, 45, 60])
                if rng.random() < 0.5:                       # (and on to a ladder)
                    o.append((s + 9, "down Up"))
                    new = new | {"Up"}
        else:
            if n.st == CLIMB:
                new = rng.choice([("Up",)] * 3 + [("Down",)] * 2 + [("Right",), ("Left",), ("Right", "Up"), ("Left", "Up")])
            else:
                new = rng.choice([("Right",)] * 5 + [("Left",)] * 5 + [()] * 2 + [("Down",)] * 2 + [("Up",)] * 2 + [("Right", "Up"), ("Left", "Up")])
            new = frozenset(new)
            o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, new)]
            long, when = rng.choice([10, 18, 28, 40, 55, 75, 100, 130] if not n.air else [28, 55, 75, 100, 130]), rng.choice([1, 1, 1, 6, 14])
            jump = rng.choice([0, 0, 90, 180, 400, 400, 400])
            end = n.step + long
            if n.st == CLIMB and new & {"Left", "Right"} and rng.random() < 0.7:
                # off a ladder with a real jump: let go of Up / Down first
                o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, frozenset())]
                o += [(s + 9, "down " + k) for k in sorted(new - {"Up", "Down"})] + [(s + 10, "tap Space 400")]
                end = n.step + rng.choice([24, 32, 40, 55, 70])
                if rng.random() < 0.6:                   # (and on to the next ladder)
                    o.append((s + rng.randint(16, 23), "down Up"))
                    new = new | {"Up"}
                else:
                    new = new - {"Up", "Down"}
            elif jump and when < long:
                o.append((s + when, "tap Space %d" % jump))
        lift = (int(n.x // CELL), int((n.y + FEET) // CELL)) in self.map.moving
        if n.st not in (ROPE, CLIMB) and not n.air and rng.random() < (0.25 if lift else 0.12):
            # to a lift or a peg that is there for a moment only, and at once on (back, mostly)
            to, on = rng.choice([("Right", "Left"), ("Left", "Right"), ("Right", "Left"), ("Left", "Right"), ("Right", "Right"), ("Left", "Left")])
            w = rng.choice([0, 0, 5, 10, 16])
            j = w + rng.randint(22, 48)
            o = [(s, l.split(None, 1)[1]) for l in self.change(s, n.keys, frozenset([to]))]
            o += [(s + w + 1, "tap Space 400")]
            o += [(s + j, l.split(None, 1)[1]) for l in self.change(s + j, frozenset([to]), frozenset([on]))] + [(s + j + 1, "tap Space 400")]
            end, new = n.step + j + rng.choice([30, 45, 60]), frozenset([on])
        if self.strike and rng.random() < 0.6 and end - s > 8:
            o.append((rng.randint(s + 4, end - 1), "tap Left Ctrl 80"))
        if s - inv > INVULNERABLE_EVERY and not self.armed:   # (it would take the magic sword away)
            inv = s
            o.insert(0, (s, "cmd invulnerable"))
        o.sort(key=lambda q: q[0])
        return ["@%d %s" % q for q in o], end, new, inv

    def seek(self, snap, root, goal, last, until=None):
        """Towards goal, or till until(log) is true. -> (node, finished) or None"""
        self.map.aim(*goal)
        far = lambda n: self.map.far(n.x, n.y, n.st, n.air) - (150 if n.st == ROPE else 0)
        root.d = far(root)
        root.visits = root.busy = 0
        t0 = said = time.time()
        better = t0
        alive, cells, running, best, tries = [root], {}, {}, root, 0
        while time.time() - better < self.budget:
            while len(running) < 2:
                free = [n for n in alive if n.busy < 2]
                if self.rng.random() < 0.35:
                    free = self.rng.sample(free, min(len(free), 12))
                n = min(free, key=lambda n: n.d + 18 * n.visits + self.rng.random() * 60 + (n.step - root.step if self.armed else 0))
                k = self.keys_from(n)
                n.visits += 1
                n.busy += 1
                running[snap.start(n.name, k[0], k[1])] = (n,) + k
            what, name = snap.answer()
            if what == "timeout":
                self.say("   the game does not answer")
                return None
            if name not in running:
                continue
            p, lines, end, keys, inv = running.pop(name)
            p.busy -= 1
            tries += 1
            log = snap.log(name)
            ss = samples(log)
            if last and not self.has_warp and DONE in log.lower():
                return Node(name, p, lines, end, keys, 0, 0, 0, inv, 0, 0), True
            if what != "ready" or not ss or "no claw" in log or any(s.hp <= 0 or "death" in s.anim for s in ss):
                snap.drop(name)
                continue
            q = ss[-1]
            n = Node(name, p, lines, end, keys, q.x, q.y, q.st, inv, 0, 0)
            n.air = q.air
            where = [(p.x, p.y)] + [(a.x, a.y) for a in ss]
            if last and self.has_warp and self.room and abs(q.x - self.room[1]) + abs(q.y - self.room[2]) < 900 and \
                    any(math.hypot(a[0] - goal[0], a[1] - goal[1]) < 250 for a in where):
                return n, False                          # (not a new life at a flag near by)
            if any(abs(a[0] - b[0]) + abs(a[1] - b[1]) > 250 for a, b in zip(where, where[1:])):
                snap.drop(name)                          # (a warp or a new life)
                continue
            n.d = far(n)
            if until(log) if until else not last and math.hypot(q.x - goal[0], q.y - goal[1]) < 90:
                for z in alive:
                    if z is not p:
                        snap.drop(z.name)
                return n, False
            if q.st == ROPE:
                cell = ("rope", int(q.x // 150), (end // 8) % 24)
            elif (int(q.x // CELL), int((q.y + FEET) // CELL)) in self.map.moving:
                cell = ("lift", int(q.x // 50), int(q.y // 50), (end // 15) % 20)
            else:
                cell = (int(q.x // 40), int(q.y // 40), q.st == CLIMB, (end // 25) % 12 if n.d < best.d + 900 and not q.air else 0)
            old = cells.get(cell)
            if n.d > 1e8 or (old and old.step <= end) or (self.armed and end > root.step + SWORD_STEPS):
                snap.drop(name)
                continue
            if old and old in alive and not old.busy:
                alive.remove(old)
                snap.drop(old.name)
            cells[cell] = n
            alive.append(n)
            if n.d < best.d - 1 and (q.st == ROPE or not q.air or n.d < best.d - 250):
                if n.d < best.d - 40:
                    better = time.time()
                best = n
                if self.keep:
                    open(self.keep, "w").write("\n".join(self.base + n.script()) + "\n")
            if len(alive) > 90:
                for z in sorted((z for z in alive if not z.busy and z is not root), key=lambda z: -(z.d + 18 * z.visits))[:20]:
                    alive.remove(z)
                    snap.drop(z.name)
                    for c in [c for c, v in cells.items() if v is z]:
                        del cells[c]
            if time.time() - said > 20:
                said = time.time()
                self.say("   %3.0f s: %.0f px to go, at %.0f,%.0f, step %d, %d tries" % (said - t0, best.d, best.x, best.y, best.step, tries))
                if os.environ.get("ROUTES_DEBUG"):
                    for z in sorted(alive, key=lambda z: z.d)[:12]:
                        self.say("       %.0f at %.0f,%.0f state %d air %d visits %d %s" % (z.d, z.x, z.y, z.st, z.air, z.visits, "+".join(sorted(z.keys))))
        while running:                                       # (their answers would mix with the next search's)
            what, name = snap.answer()
            if what == "timeout":
                break
            if running.pop(name, None):
                snap.drop(name)
        for z in alive:
            if z is not root and z is not best:
                snap.drop(z.name)
        self.say("   stuck %.0f px before %.0f,%.0f, at %.0f,%.0f, step %d" % ((best.d,) + tuple(goal) + (best.x, best.y, best.step)))
        return None

    def run(self):
        end = self.look()
        self.say("   from the start to %.0f,%.0f" % end)
        snap = Snapshots(self.game, self.base, self.start)
        try:
            ss = samples(open(snap.dir + "/boot.log", errors="replace").read())
            inv = max([step_of(l) for l in self.base if l.endswith("cmd invulnerable")] + [40])
            held = set()
            for l in self.base:
                w = l.split(None, 2)
                if l[0] == "@" and w[1] == "down":
                    held.add(w[2])
                elif l[0] == "@" and w[1] == "up":
                    held.discard(w[2])
            n = Node("root", None, [], self.start, frozenset(held), ss[-1].x, ss[-1].y, ss[-1].st, inv, 0, 0)
            finished = False
            for i, goal in enumerate([] if self.at_boss else self.vias + [end]):
                got = self.seek(snap, n, goal, i == len(self.vias))
                if not got:
                    return None
                n, finished = got
                self.say("   there, step %d" % n.step)
                if self.keep:
                    open(self.keep, "w").write("\n".join(self.base + n.script()) + "\n")
            if not finished:
                n = self.fight(snap, n)
                if not n:
                    if self.keep and getattr(self, "last", None):
                        open(self.keep, "w").write("\n".join(self.base + self.last.script()) + "\n")
                    return None
            return self.base + n.script(), n.step
        finally:
            snap.close()
            for f in glob.glob(snap.dir + "/*"):
                os.remove(f)
            os.rmdir(snap.dir)


def find(a, say):
    level = int(a.only[0])
    f = os.path.join(ROUTES, "l%02d_%s.txt" % (level, a.name or "level"))
    base, start = None, 60
    if a.go_on:                                          # (keys kept from an earlier search)
        t = open(a.go_on).read().split("\n")
        start = a.at or max(step_of(l) for l in t if l.startswith("@")) + 20
        base = [l for l in t if l and l[0] != "#" and (l[0] != "@" or step_of(l) < start)]
    t0 = time.time()
    vias = [tuple(map(float, v.split(","))) for v in a.via]
    say("level %d" % level)
    finder = Finder(a.game, level, vias, a.budget, a.seed, say, a.keep, base, start)
    finder.at_boss = a.boss
    got = finder.run()
    if not got:
        return False
    lines, end = got
    text = ["# Level %d from the start to its end%s. noBox / tiles5." % (level, " and the gem" if level in BOSSES else ""),
            "# Assisted run: health recovery and temporary invulnerability, no teleport, speed or jump modifiers.",
            "# Keys found by a search (scripts/routes.py find), so some moves look odd."]
    text += [l for l in lines if l[0] != "@"] + sorted((l for l in lines if l[0] == "@"), key=step_of) + ["@%d quit" % (end + 600)]
    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as t:
        t.write("\n".join(text) + "\n")
    ok, ss = play(a.game, t.name)
    if not ok:
        say("   the found keys did not work in a plain run (%s)" % t.name)
        return False
    open(f, "w").write(open(t.name).read())
    write_path(f[:-4] + ".path", ss)
    os.remove(t.name)
    say("   found in %.0f s, ends at step %d: %s" % (time.time() - t0, ss[-1].step, os.path.relpath(f, REPO)))
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="/tmp/rt")
    ap.add_argument("--budget", type=float, default=600, help="seconds without getting further on the way, and for the boss of one route")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--keep", default="", help="write the keys to this file as the search goes (find), or as far as a mended route got (fix)")
    ap.add_argument("--phase", type=int, default=0, help="fix: period (steps) of the level's pegs that come and go, if it "
                                                         "gets stuck at them (level 11: 192, level 12: 225)")
    ap.add_argument("what", choices=["check", "fix", "find"])
    ap.add_argument("only", nargs="*", help="routes whose name has one of these (default: all); find: the level's number")
    ap.add_argument("--name", default="", help="find: name of the new route (l07_NAME.txt)")
    ap.add_argument("--via", action="append", default=[], metavar="X,Y", help="find: a place to pass on the way")
    ap.add_argument("--go-on", default="", metavar="FILE", help="start with the keys of this file (from --keep)")
    ap.add_argument("--at", type=int, default=0, help="find: ... up to this step")
    ap.add_argument("--boss", action="store_true", help="find: ... which is already in front of the boss: only the fight is looked for")
    a = ap.parse_args()
    bad = 0

    def say(t):
        print(t, flush=True)

    if a.what == "find":
        sys.exit(0 if find(a, say) else 1)
    for f in sorted(glob.glob(os.path.join(ROUTES, "*.txt"))):
        r = Route(f)
        if a.only and not any(o in r.name for o in a.only):
            continue
        ok, ss = play(a.game, f)
        end = "x %.0f, y %.0f, step %d" % (ss[-1].x, ss[-1].y, ss[-1].step) if ss else "no Claw in the log"
        say("%-22s %s  %s" % (r.name, "ok    " if ok else "BROKEN", end))
        if ok:
            if not r.path and a.what == "fix":
                write_path(f[:-4] + ".path", ss)
            continue
        if a.what == "check":
            bad += 1
            continue
        if not r.path:
            say("   no .path file beside it: play it with \"fix\" on a build where it still works")
            bad += 1
            continue
        t0 = time.time()
        fixer = Fixer(a.game, r, a.budget, a.seed, say, a.keep)
        fixer.phase = a.phase
        if a.go_on:
            fixer.go_on(a.go_on)
        got = fixer.run()
        if not got:
            bad += 1
            continue
        lines, end, marks = got
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as t:
            t.write(with_notes(r, lines, end + 600, marks))
        ok, ss = play(a.game, t.name)
        if ok:
            open(f, "w").write(open(t.name).read())
            write_path(f[:-4] + ".path", ss)
            say("   mended in %.0f s, ends at step %d" % (time.time() - t0, ss[-1].step))
            os.remove(t.name)
        else:
            say("   the mended keys did not work in a plain run (%s)" % t.name)
            bad += 1
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
