#!/usr/bin/env python3
"""Whole-level routes (tests/routes/*.txt) for the desktop (Linux) build.

    scripts/routes.py --game /tmp/rt check [l06 ...]    play them: does Claw still finish the level?
    scripts/routes.py --game /tmp/rt fix   [l06 ...]    play them again, mending the broken ones

A route is keys pressed at fixed steps, so every change of the physics breaks it. "fix"
does not need the old physics: beside each route lies its .path file (where Claw was
every few steps when it last worked), and the tool leads Claw along that path. It keeps
snapshots of the running game (the "fork" command of Autoplay.cpp), from each plays the
route's own keys, then the keys moved by a few steps, then others, and goes on from
whichever got furthest. Bosses are fought anew (their moves depend on chance), and the
gem is jumped for. A mended route is played from the start in a plain run before the
files are written; one that cannot be mended is left as it was.

--game: folder with openclaw, data/<lang>/CLAW.REZ, ASSETS.ZIP ... as for physics_test.py,
        best a build without Box2D (-DRECLAW_NO_BOX2D=ON).
"""
import argparse, bisect, glob, math, os, random, re, select, signal, subprocess, sys, tempfile, time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ROUTES = os.path.join(REPO, "tests", "routes")
LOG_RE = re.compile(r"log pos=([-\d.]+),([-\d.]+) vel=([-\d.]+),([-\d.]+) st=(-?\d+) air=(-?\d+) climb=(-?\d+) "
                    r"ground=(-?\d+) hp=(-?\d+) anim=(.*?) score=(-?\d+) step=(\d+)")
BOSS_RE = re.compile(r"watch (\S+)#\d+ pos=([-\d.]+),([-\d.]+) .*anim=(.*) hp=(-?\d+) fr=")
GEM_RE = re.compile(r"watch \S*GEM#\d+ pos=([-\d.]+),([-\d.]+)")
BOSSES = {2: "LaRaux", 4: "Katherine", 6: "Wolvington", 8: "Gabriel", 10: "Marrow", 12: "Aquatis", 13: "RedTail", 14: "Omar"}
DONE = "states/booty"        # the score screen's sounds: the level is finished
CLIMB, ROPE = 5, 15          # ClawState
INVULNERABLE_EVERY = 800     # steps


def step_of(line):
    return int(line[1:].split(None, 1)[0])


def game_env(script, extra=None):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", LP_NUM_THREADS="0",
               RECLAW_AUTOPLAY=os.path.abspath(script), RECLAW_FAST="1", RECLAW_PHYSICS="tiles5",
               RECLAW_WINDOW="320x180@0.25")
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
        self.visits = self.busy = 0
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
    START = 60

    def __init__(self, game, route, budget, seed, say, keep=""):
        self.keep = keep
        self.r, self.game, self.budget, self.say = route, game, budget, say
        self.rng = random.Random(seed)
        self.first = [l for l in route.head if not l.startswith("#")]
        self.base = self.first + ["@20 cmd godhits", "@40 cmd invulnerable", "@50 log 50"]
        self.boss = route.boss_step()
        self.end = self.boss or route.path[-1][0]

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
        while time.time() - t0 < self.budget:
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
            if off > 170 or cells.get(cell, 0) >= 2:
                snap.drop(name)
                continue
            cells[cell] = cells.get(cell, 0) + 1
            n.cell = cell
            alive.append(n)
            if n.worth() > best.at - 1.5 * best.off and n.off < 45:
                best = n
            if len(alive) > 60:
                for z in sorted((z for z in alive if not z.busy), key=Node.worth)[:20]:
                    alive.remove(z)
                    if z.cell in cells:
                        cells[z.cell] -= 1
                    snap.drop(z.name)
            if time.time() - said > 20:
                said = time.time()
                self.say("   %3.0f s: step %d of %d, %d tries" % (said - t0, best.at, self.end, tries))
        self.say("   stuck at step %d of %d (x %.0f, y %.0f)" % (best.at, self.end, best.x, best.y))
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
        ready = next((b.step for a, b in zip(ss, ss[1:]) if abs(a.x - b.x) > 0.5), None)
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
            name, ok, log = snap.many(cur.name, [(["@%d watch GEM 100 100000" % (s + wait - 1)], s + wait)])[0]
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
        root = Node("root", None, [], self.START, frozenset(), self.r.path[0][1], self.r.path[0][2], 1, 40, self.START, 0)
        snap = Snapshots(self.game, self.base, self.START)
        try:
            got = self.walk(snap, root)
            if not got:
                return None
            n, finished = got
            if not finished:
                self.say("   at the boss, step %d" % n.step)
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


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default="/tmp/rt")
    ap.add_argument("--budget", type=float, default=600, help="seconds for the way and for the boss of one route")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--keep", default="", help="write the keys of a failed boss fight to this file")
    ap.add_argument("what", choices=["check", "fix"])
    ap.add_argument("only", nargs="*", help="routes whose name has one of these (default: all)")
    a = ap.parse_args()
    bad = 0

    def say(t):
        print(t, flush=True)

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
        got = Fixer(a.game, r, a.budget, a.seed, say, a.keep).run()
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
