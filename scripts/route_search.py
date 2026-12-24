#!/usr/bin/env python3
"""Finds the keys of a whole-level route (tests/routes) by branching the running game.

The game stops at the script command "explore" (Util/AutoplayExplore.inc) and
becomes a snapshot. This script forks it, plays random moves in the copies and
goes on from those that got closest to the next waypoint. Linux only; needs
CLAW.REZ in the game folder, numpy and scipy, and gcc for a small helper.

  route_search.py walk  LEVEL "x,y;x,y;r x,y;..." OUT.json [--start IN.json] [--waits 0.3]
      waypoints: where Claw's centre should be (a floor's top minus 64); "r" = holding
      the rope hung at x,y. OUT.json.wpN is written at each one: --start goes on from it.
  route_search.py boss  LEVEL ACTOR IN.json OUT.json
      fights ACTOR (Level10_Marrow ...) from IN.json until its health is 0
  route_search.py write LEVEL IN.json tests/routes/NAME.txt "title" ["step:comment" ...]

--game: folder as for physics_test.py, with a build that has "explore".
"""
import argparse, heapq, json, os, random, signal, socket, struct, subprocess, sys, tempfile, time, zlib

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KEYS = [(1, "Left"), (2, "Right"), (4, "Up"), (8, "Down"), (16, "Space"), (32, "Left Ctrl"),
        (64, "Left Alt"), (128, "Left Shift")]
L, R, UP, DOWN, JUMP, HIT, THROW, AMMO = (k for k, _ in KEYS)
SWORDS = [(256, "cmd firesword"), (512, "cmd frostsword")]      # console commands, for Omar's rings
FIRST = 51            # step of the first move ("explore" runs at 50)
CELL = 8              # px of the collision map
ROPE = 15             # ClawState_HoldingRope
SHIM = """
#define _GNU_SOURCE
#include <pthread.h>
#include <dlfcn.h>
/* a forked copy has one thread: locks held by the others at the fork never open */
int reclaw_no_locks = 0;
#define W(n) int n(pthread_mutex_t *m) { static int (*r)(pthread_mutex_t *); if (reclaw_no_locks) return 0; \\
    if (!r) r = dlsym(RTLD_NEXT, #n); return r(m); }
W(pthread_mutex_lock) W(pthread_mutex_unlock) W(pthread_mutex_trylock)
"""


# ---- level map -------------------------------------------------------------
def collision_map(rez, level):
    """8 px grid of the action plane (0 free, 1 solid, 2 ground, 3 climb, 4 death) and the start."""
    import numpy as np
    sys.path.insert(0, os.path.join(REPO, "scripts", "windows", "testing", "skrypty"))
    sys.dont_write_bytecode = True
    from boss_levels import rez_index
    files, data = rez_index(rez)
    off, size = files["level%d/worlds/world.wwd" % level]
    w = data[off:off + size]
    start = struct.unpack_from("<ii", w, 720)
    n, planes, descs = struct.unpack_from("<3I", w, 732)
    if struct.unpack_from("<I", w, 8)[0] & 2:
        w = w[:1524] + zlib.decompress(w[1524:])
    for i in range(n):
        p = planes + 160 * i
        if struct.unpack_from("<I", w, p + 8)[0] & 1:
            nx, ny = struct.unpack_from("<2I", w, p + 96)
            tiles = np.frombuffer(w, "<i4", nx * ny, struct.unpack_from("<I", w, p + 132)[0]).reshape(ny, nx)
    k = 64 // CELL
    kinds, o = [], descs + 32
    for _ in range(struct.unpack_from("<I", w, descs + 8)[0]):
        kind, _u, _w, _h, attr = struct.unpack_from("<5I", w, o)
        o += 20
        t = np.full((k, k), attr, np.uint8)
        if kind == 2:                       # another attribute inside a rectangle
            inside, x0, y0, x1, y1 = struct.unpack_from("<I4i", w, o)
            o += 20
            x0, y0, x1, y1 = (int(np.clip(round(v / CELL), 0, k)) for v in (x0, y0, x1 + 1, y1 + 1))
            t[y0:y1, x0:x1] = inside
        kinds.append(t)
    grid = np.zeros((ny * k, nx * k), np.uint8)
    for y in range(ny):
        for x in range(nx):
            if 0 <= tiles[y, x] < len(kinds):
                grid[y * k:y * k + k, x * k:x * k + k] = kinds[tiles[y, x]]
    return grid, start


class Distance:
    """Way through the air from anywhere near to the goal, in px (up costs more)."""

    def __init__(self, grid, goal, frm):
        import numpy as np
        from scipy.ndimage import binary_dilation
        self.goal = goal
        lo = [max(0, int((min(goal[i], frm[i]) - 1600) / CELL)) for i in (0, 1)]
        hi = [int((max(goal[i], frm[i]) + 1600) / CELL) for i in (0, 1)]
        self.lo = lo
        g = grid[lo[1]:hi[1], lo[0]:hi[0]]
        shut = binary_dilation(g == 1, np.ones((9, 3), bool)) | binary_dilation(g == 4, np.ones((3, 3), bool))
        h, w = shut.shape
        self.d = d = np.full((h, w), 1e9, np.float32)
        cx, cy = int(goal[0] / CELL) - lo[0], int(goal[1] / CELL) - lo[1]
        q = []
        for y in range(max(0, cy - 6), min(h, cy + 7)):
            for x in range(max(0, cx - 3), min(w, cx + 4)):
                if not shut[y, x]:
                    d[y, x] = 0
                    q.append((0.0, y, x))
        heapq.heapify(q)
        while q:
            c, y, x = heapq.heappop(q)
            if c > d[y, x]:
                continue
            for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                Y, X = y + dy, x + dx
                if 0 <= Y < h and 0 <= X < w and not shut[Y, X]:
                    n = c + (1.6 if dy == 1 else 1.0)
                    if n < d[Y, X]:
                        d[Y, X] = n
                        heapq.heappush(q, (n, Y, X))

    def __call__(self, x, y):
        cx, cy = int(x / CELL) - self.lo[0], int(y / CELL) - self.lo[1]
        part = self.d[max(0, cy - 4):max(0, cy + 5), max(0, cx - 2):max(0, cx + 3)]
        m = float(part.min()) if part.size else 1e9
        return m * CELL if m < 1e8 else 1e5 + abs(x - self.goal[0]) + abs(y - self.goal[1])


# ---- script lines ----------------------------------------------------------
def head(level):
    return "wait 2000\nlevel %d\nwaitplay\n@20 cmd godhits\n@40 cmd invulnerable\n" % level


def lines(moves, release=True):
    """[[keys, steps], ...] -> script lines (as Explore::Step plays them) and the step after them."""
    held, t, ev = 0, FIRST, []
    for keys, steps in list(moves) + ([[0, 0]] if release else []):
        ev += [(t, 0, "up " + n) for b, n in KEYS if held & b and not keys & b]
        ev += [(t, 1, "down " + n) for b, n in KEYS if keys & b and not held & b]
        ev += [(t, 1, c) for b, c in SWORDS if keys & b and not held & b]
        held = keys
        t += steps
    ev += [(s, 2, "cmd invulnerable") for s in range(1500, t, 1500)]
    ev.sort(key=lambda e: e[:2])
    return [(s, "@%d %s" % (s, c)) for s, _, c in ev], t


# ---- the game and its copies -----------------------------------------------
class State:
    def __init__(self, text):
        v = text.split()
        self.id, self.step = int(v[0]), int(v[1])
        self.x, self.y = float(v[2]), float(v[3])
        self.state, _air, self.climb, self.ground, self.hp = map(int, v[6:11])
        self.lost, self.play, self.boss_hp = int(v[12]), int(v[13]), int(v[14])
        self.bx, self.by = float(v[15]), float(v[16])
        self.parent, self.moves, self.tries, self.h = None, [], 0, 0.0


class Game:
    def __init__(self, folder, exe, level, moves, boss=""):
        self.base = [list(m) for m in moves]
        if self.base and self.base[-1][0]:
            self.base.append([0, 1])        # keys let go before the snapshot
        self.dir = tempfile.mkdtemp(prefix="route")
        shim = os.path.join(self.dir, "shim.so")
        subprocess.run(["gcc", "-O2", "-shared", "-fPIC", "-x", "c", "-", "-o", shim, "-ldl"], input=SHIM.encode(), check=True)
        ls, t = lines(self.base, False)
        script = os.path.join(self.dir, "start.txt")
        with open(script, "w") as f:
            f.write(head(level) + "\n".join(s for _, s in ls) + "\n@%d explore\n" % (t - 1))
        self.key = self.dir
        self.ctl = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.ctl.bind("\0" + self.key + ".ctl")
        self.out = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
        env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="software",
                   SDL_FRAMEBUFFER_ACCELERATION="0", LP_NUM_THREADS="0",       # no driver threads: they are not forked
                   RECLAW_FAST="1", RECLAW_NO_SOUNDS="1", RECLAW_NO_SAVES="1", RECLAW_WINDOW="320x180@0.25", RECLAW_PHYSICS="tiles5",
                   RECLAW_AUTOPLAY=script,
                   RECLAW_EXPLORE=self.key, RECLAW_EXPLORE_WATCH=boss, LD_PRELOAD=shim)
        self.proc = subprocess.Popen([os.path.abspath(os.path.join(folder, exe))], cwd=folder, env=env,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        self.ctl.settimeout(900)
        self.root = State(self.ctl.recv(500).decode())
        self.next, self.flying, self.runs, self.deaths = 1, {}, 0, 0

    def send(self, i, text):
        try:
            self.out.sendto(text.encode(), "\0" + self.key + ".%d" % i)
            return True
        except OSError:
            return False

    def drop(self, n):
        self.send(n.id, "q")

    def play(self, n, moves):
        n.tries += 1
        if not self.send(n.id, "f %d " % self.next + " ".join("%d:%d" % tuple(m) for m in moves)):
            return False
        self.flying[self.next] = (n, moves, time.time())
        self.next += 1
        return True

    def result(self):
        """The next copy that finished its moves; None: died, hung or late."""
        for i in [i for i, f in self.flying.items() if time.time() - f[2] > 3.5]:
            self.flying.pop(i)[0].tries += 2
            self.deaths += 1
        if not self.flying:
            return None
        self.ctl.settimeout(3.2)
        try:
            s = State(self.ctl.recv(500).decode())
        except socket.timeout:
            return None
        if s.id not in self.flying:
            self.drop(s)
            return None
        s.parent, s.moves, _ = self.flying.pop(s.id)
        self.runs += 1
        if s.lost or s.hp <= 0:
            self.deaths += 1
            return None
        return s

    def path(self, n):
        m = []
        while n.parent is not None:
            m = n.moves + m
            n = n.parent
        return self.base + [list(x) for x in m]

    def save(self, n, name):
        with open(name, "w") as f:
            json.dump(dict(moves=self.path(n), x=n.x, y=n.y, step=n.step), f)

    def close(self):
        os.killpg(self.proc.pid, signal.SIGKILL)


# ---- walking to waypoints --------------------------------------------------
def walk_moves(n, waits, hops=False):
    r, pick, num = random.random(), random.choice, random.randint
    d = pick((L, R))
    if hops and n.ground and random.random() < .6:      # short jumps from peg to peg
        return [(d, num(1, 4)), (d | JUMP, num(6, 18)), (d, num(2, 24)), (0, num(1, 5))]
    if n.state == ROPE:                     # wait for the swing, then off it
        t = num(1, 130)
        if random.random() < .3:
            return [(0, t), (pick((JUMP | UP, JUMP | UP, JUMP | UP | d)), 24), (UP, num(5, 40))]
        return [(0, t), (d | JUMP, pick((12, 24))), (pick((d, d, d | UP)), num(5, 40))]
    m = [(0, num(3, 120))] if random.random() < waits else []
    if n.climb:
        if r < .45: return m + [(UP, num(15, 90))]
        if r < .60: return m + [(DOWN, num(15, 90))]
        if r < .90: return m + [(d, 2), (d | JUMP, pick((8, 16, 24))), (d, num(5, 30))]
        return m + [(d, num(10, 40))]
    if random.random() < .15:               # up a ladder above
        u = pick((8, 16, 24))
        if random.random() < .5:
            return m + [(d, pick((1, 4, 10, 18, 26))), (JUMP | UP, u), (UP, num(10, 60))]
        return m + [(d, 1), (d | JUMP, u), (d | UP, num(3, 25)), (UP, num(5, 50))]
    if r < .25: return m + [(d, pick((6, 12, 20, 30, 45, 70)))]
    if r < .62: return m + [(d, 1), (d | JUMP, pick((4, 10, 18, 26))), (d, num(5, 45))]
    if r < .70: return m + [(JUMP, pick((10, 24))), (d | JUMP, num(4, 12)), (d, num(5, 35))]
    if r < .76: return m + [(d, 1), (d | JUMP, 24), (L + R - d, num(8, 30))]
    if r < .84: return m + [(UP, num(10, 70))]
    if r < .88: return m + [(DOWN, num(10, 60))]
    if r < .96: return m + [(0, pick((10, 25, 50, 90)))]
    if r < .98: return m + [(d | JUMP, 24), (d | UP, 30), (UP, 30)]
    return m + [(0, 2), (HIT, 5), (0, 25)]


def walk(a):
    points = [(w.strip().startswith("r"), tuple(float(v) for v in w.strip().lstrip("r").split(","))) for w in a.waypoints.split(";")]
    grid, start = collision_map(a.rez, a.level)
    had = json.load(open(a.start)) if a.start else None
    g = Game(a.game, a.exe, a.level, had["moves"] if had else [])
    try:
        n = g.root
        there = [n]
        if had and (abs(n.x - had["x"]) > 20 or abs(n.y - had["y"]) > 12):
            sys.exit("%s does not get Claw to %.0f,%.0f but to %.0f,%.0f" % (a.start, had["x"], had["y"], n.x, n.y))
        for i, (rope, goal) in enumerate(points):
            there, n = one_waypoint(g, grid, there, rope, goal, a)
            g.save(n, a.out if there else a.out + ".best")
            if not there:
                sys.exit("waypoint %d (%.0f,%.0f): gave up at %.0f,%.0f, see %s.best" % (i, *goal, n.x, n.y, a.out))
            g.save(n, "%s.wp%d" % (a.out, i))
            print("== waypoint %d (%.0f,%.0f) at step %d, runs %d" % (i, *goal, n.step, g.runs), flush=True)
    finally:
        g.close()


def one_waypoint(g, grid, first, rope, goal, a):
    """From the states "first" to the goal: up to 12 that got there (at different moments, for pegs and lifts) and the first / best."""
    far = Distance(grid, goal, (first[0].x, first[0].y))
    cell = lambda n: (int(n.x // 32), int(n.y // 32), n.climb, 1 if n.ground else 2 if n.state == ROPE else 0,
                      n.step % a.phase // (12 if a.speed else 32) if a.phase else 0)
    rank = lambda n: n.h + n.tries * 60 + (n.step - first[0].step) * a.speed
    for n in first:
        n.h, n.tries = far(n.x, n.y), 0
    live, seen, best, t0, told = list(first), set(map(cell, first)), min(first, key=rank), time.time(), 0
    there, since = [], 0
    while time.time() - t0 < a.time and len(there) < 12 and not (there and time.time() - since > a.more):
        while len(g.flying) < a.jobs and live:
            n = random.choice(heapq.nsmallest(25, live, key=rank)) if random.random() < .75 else \
                min(random.sample(live, min(len(live), 60)), key=lambda n: n.tries * 3 + n.h / 4000)
            if not g.play(n, walk_moves(n, a.waits, a.speed > 0)):
                live.remove(n)
        s = g.result()
        if s is None:
            continue
        s.h = far(s.x, s.y)
        if not s.play or s.parent not in live and s.parent is not best or cell(s) in seen:
            g.drop(s)
            continue
        seen.add(cell(s))
        live.append(s)
        if s.h < best.h:
            best = s
        dx, dy = abs(s.x - goal[0]), s.y - goal[1]
        if (rope and s.state == ROPE and dx < 140 and 0 < dy < 330) or \
                (not rope and dx < 40 and abs(dy) < 70 and (s.ground or s.climb)):
            there.append(s)
            since = since or time.time()
        if len(live) > a.cap:               # each copy keeps about 20 MB of its own
            live.sort(key=rank)
            for n in live[int(a.cap * .85):]:
                if n is not best and n not in there:
                    g.drop(n)
            live = live[:int(a.cap * .85)]
        if time.time() - told > 20:
            told = time.time()
            print("%4ds runs %d live %d dead %d best %.0f px away at %.0f,%.0f" %
                  (told - t0, g.runs, len(live), g.deaths, best.h, best.x, best.y), flush=True)
    for n in live + [best]:
        if there and n not in there:
            g.drop(n)
    return there, there[0] if there else best


# ---- a boss ----------------------------------------------------------------
def boss_moves(n, throws, swords=False):
    if swords and random.random() < .35:
        return [(random.choice((256, 512)), 1), (0, 1)] + boss_moves(n, throws)
    r, pick = random.random(), random.choice
    t = R if n.bx > n.x else L              # towards the boss
    o = L + R - t
    if random.random() < throws:            # the longer the key is held, the farther it flies
        return [(t, 2), (t if random.random() < .3 else 0, 1), (THROW, pick((3, 8, 14, 20, 28, 36, 45, 60))), (0, pick((10, 40, 90)))]
    if r < .20: return [(t, pick((4, 8, 16, 30, 50)))]
    if r < .50: return ([(t, pick((2, 5, 10, 20)))] if random.random() < .5 else []) + [(HIT, 5), (0, pick((8, 14, 20)))] * pick((1, 1, 2, 3))
    if r < .62: return [(t | JUMP, pick((6, 14, 24))), (t, pick((2, 8, 14))), (t | HIT, 5), (t, pick((5, 15, 25)))]
    if r < .72: return [(t, 1), (t | JUMP, pick((8, 16, 24))), (t, pick((5, 20, 35)))]
    if r < .78: return [(JUMP, pick((8, 24))), (HIT, 5), (0, 20)]
    if r < .84: return [(DOWN, pick((10, 30))), (DOWN | HIT, 5), (DOWN, 12)]
    if r < .90: return [(o, pick((10, 30))), (t, 3)]
    if r < .93: return [(o | JUMP, 20), (o, pick((5, 25))), (t, 3)]
    return [(0, pick((10, 30, 60, 100)))]


def boss(a):
    had = json.load(open(a.start))["moves"]
    if a.throws:                            # pistol -> magic -> dynamite
        had += [[0, 5], [AMMO, 4], [0, 6], [AMMO, 4], [0, 6]]
    g = Game(a.game, a.exe, a.level, had, a.actor)
    try:
        best = g.root
        if best.boss_hp < 0:
            sys.exit("no %s in the level" % a.actor)
        cell = lambda n: (n.boss_hp, n.step // 60, int(n.x // 80))
        rank = lambda n: n.boss_hp * 40 + n.step / a.hurry + abs(abs(n.x - n.bx) - a.reach) / 12 + abs(n.y - n.by) / 12 + n.tries * 4
        live, seen, t0, told = [best], {cell(best): 1}, time.time(), 0
        while best.boss_hp > 0 and time.time() - t0 < a.time:
            while len(g.flying) < a.jobs:
                n = random.choice(heapq.nsmallest(12, live, key=rank) if random.random() < .85 else live)
                if not g.play(n, boss_moves(n, a.throws, a.swords)):
                    live.remove(n)
            s = g.result()
            if s is None:
                continue
            s.boss_hp = max(0, s.boss_hp)   # (gone: dead)
            if s.boss_hp > s.parent.boss_hp + 30 and not s.ground:
                s.boss_hp = s.parent.boss_hp    # (Claw may be falling into the lava: only from firm ground)
            elif s.boss_hp > s.parent.boss_hp + 30:
                g.save(s, a.out)            # Omar, health back: the second half of the fight is elsewhere
                print("%s: health back to %d at step %d, he is at %.0f,%.0f" % (a.actor, s.boss_hp, s.step, s.bx, s.by))
                return
            if time.time() - told > 30:
                told = time.time()
                print("%4ds runs %d live %d dead %d, last at step %d x %.0f, boss %.0f" %
                      (told - t0, g.runs, len(live), g.deaths, s.step, s.x, s.bx), flush=True)
            if seen.get(cell(s), 0) >= 3 and s.boss_hp >= best.boss_hp:
                g.drop(s)
                continue
            seen[cell(s)] = seen.get(cell(s), 0) + 1
            live.append(s)
            if s.boss_hp < best.boss_hp:
                best = s
                g.save(best, a.out)
                print("%4ds %s: health %d at step %d" % (time.time() - t0, a.actor, s.boss_hp, s.step), flush=True)
            live.sort(key=rank)
            for n in live[a.cap:]:
                g.drop(n)
            live = live[:a.cap]
        if best.boss_hp > 0:
            sys.exit("%s still has %d" % (a.actor, best.boss_hp))
    finally:
        g.close()


def write(a):
    ls, t = lines(json.load(open(a.start))["moves"])
    notes = sorted((int(n.split(":", 1)[0]), n.split(":", 1)[1]) for n in a.notes)
    out = ["# " + a.title,
           "# Assisted run: health recovery and temporary invulnerability, no teleport, speed or jump modifiers.",
           "# RECLAW_NO_SAVES=1 RECLAW_NO_SOUNDS=1 RECLAW_FAST=1 RECLAW_WINDOW=320x180@0.25 RECLAW_PHYSICS=tiles5",
           "# The keys were found by a search (branches of the running game), so some moves look odd.",
           head(a.level) + "@50 log 50"]
    for step, line in ls:
        while notes and step >= notes[0][0]:
            out += ["", "# " + notes.pop(0)[1]]
        out.append(line)
    with open(a.out, "w") as f:
        f.write("\n".join(out) + "\n@%d quit\n" % (t + 300))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="what", required=True)
    w, b, o = sub.add_parser("walk"), sub.add_parser("boss"), sub.add_parser("write")
    for p in (w, b, o):
        p.add_argument("level", type=int)
    w.add_argument("waypoints"); w.add_argument("out"); w.add_argument("--start", default="")
    w.add_argument("--waits", type=float, default=.2, help="how often to wait first (toggling pegs, lifts: 0.3)")
    w.add_argument("--phase", type=int, default=0, help="period (steps) of pegs that come and go (192): the same place counts "
                   "as new in another part of it")
    w.add_argument("--speed", type=float, default=0, help="px that a step of time costs (1: where pegs must be passed quickly)")
    w.add_argument("--more", type=float, default=6, help="seconds to look for other ways to a waypoint once there")
    b.add_argument("actor"); b.add_argument("start"); b.add_argument("out")
    b.add_argument("--throws", type=float, default=0, help="how often to throw dynamite (Aquatis: 0.4)")
    b.add_argument("--reach", type=int, default=60, help="px from the boss to keep to (Aquatis: 250)")
    b.add_argument("--swords", action="store_true", help="fire and ice swords from the console (Omar)")
    b.add_argument("--hurry", type=float, default=12, help="steps that weigh as much as 1 px (more: waits for longer)")
    o.add_argument("start"); o.add_argument("out"); o.add_argument("title"); o.add_argument("notes", nargs="*")
    for p in (w, b):
        p.add_argument("--game", default="/tmp/rt")
        p.add_argument("--exe", default="openclaw")
        p.add_argument("--rez", default="", help="default: data/*/CLAW.REZ of the game folder")
        p.add_argument("--time", type=float, default=900, help="seconds for a waypoint / the boss")
        p.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
        p.add_argument("--cap", type=int, default=180, help="copies kept (about 20 MB each)")
        p.add_argument("--seed", type=int, default=1)
    a = ap.parse_args()
    if a.what != "write":
        random.seed(a.seed)
        if not a.rez:
            import glob
            found = sorted(glob.glob(os.path.join(a.game, "data", "*", "CLAW.REZ")))
            a.rez = found[0] if found else sys.exit("no CLAW.REZ in %s/data" % a.game)
    {"walk": walk, "boss": boss, "write": write}[a.what](a)


if __name__ == "__main__":
    main()
