"""Level geometry dumped by the tester ("dump", RouteSearch.cpp) as a 16 px grid,
and the cost fields made from it (reach.c). Places are Claw's centre."""
import ctypes, os, subprocess
import numpy as np

SOLID, SUP, LAD, NODOWN, SPRING, SLOW, FROM, TO = 1, 2, 4, 8, 16, 32, 64, 128
C = 16
KJ, RISE, K = 9, 40, 59      # cells a jump rises; levels of rise kept (springboards need more); with those of the fall (reach.c)
FOOT = 56               # centre to feet
INF = 0x3fffffff

_here = os.path.dirname(os.path.abspath(__file__))
_so = os.environ.get("REACH_SO", "/tmp/reclaw_reach.so")
if not os.path.exists(_so) or os.path.getmtime(_so) < os.path.getmtime(os.path.join(_here, "reach.c")):
    subprocess.check_call(["gcc", "-O3", "-shared", "-fPIC", os.path.join(_here, "reach.c"), "-o", _so, "-lm"])
_lib = ctypes.CDLL(_so)


class LevelMap:
    def __init__(self, dump, moving=None):
        """moving: {actor id: [(x, y) ...]} places of the path lifts over time"""
        L = [l.split() for l in open(dump)]
        self.treasure, self.box, self.lifts, self.warps, self.actors, self.springs = {}, {}, {}, {}, {}, {}
        tiles, bodies = [], []
        for a in L:
            if a[0] == "tile": tiles.append((int(a[1]),) + tuple(map(float, a[2:6])))
            elif a[0] == "body": bodies.append((int(a[1]), int(a[2])) + tuple(map(float, a[3:7])) + (int(a[7]), a[8]))
            elif a[0] == "actor":
                self.actors[int(a[1])] = (float(a[2]), float(a[3]), a[4])
                if "TREASURE" in a[4] and "MAP" not in a[4] and "CHEST" not in a[4]: self.treasure[int(a[1])] = (float(a[2]), float(a[3]))
            elif a[0] == "warp": self.warps[int(a[1])] = tuple(map(float, a[2:6]))
            elif a[0] == "spring": self.springs[int(a[1])] = (float(a[2]), float(a[3]), int(a[4]))
            elif a[0] == "lift": self.lifts[int(a[1])] = tuple(map(float, a[2:12]))
            elif a[0] == "sensor" and int(a[1]) != 9 or a[0] == "sensor" and int(a[2]) not in self.box:
                self.box[int(a[2])] = tuple(map(float, a[3:7]))
        self.W = int(max(t[3] for t in tiles) // C) + 4
        self.H = int(max(t[4] for t in tiles) // C) + 4
        self.fl = np.zeros((self.H, self.W), np.uint8)
        self.firm = np.zeros((self.H, self.W), bool)             # floors that stay where they are
        self.supy = np.zeros((self.H, self.W), np.float32)      # centre height standing there
        for k, l, t, r, b in tiles:
            if k == 1: self._block(l, t, r, b, 12, 44)
            elif k == 3: self._block(l, t, r, b, 10, 48)
        for k, l, t, r, b in tiles:
            if k in (1, 2): self._floor(l, r, t, SUP | NODOWN, True)
        moving = moving or {}
        self.jump = np.zeros((self.H, self.W), np.uint8)         # springs: cells they throw Claw up
        self.rides, self.paths, self.loops = [], [], {}
        self.brittle = np.zeros((self.H, self.W), bool)          # what gives way under him
        self.pegs = {}                                           # crumbling: {id: its cells}
        for k, i, l, t, r, b, kind, name in bodies:
            if k == 4: self._mark(l + 6, t - FOOT, r - 6, b + 28, LAD)
            elif k == 3: self._floor(l, r, t, SUP)
            elif k in (1, 2) and "Sound" not in name and "Spike" not in name and "Vent" not in name and "PunkRatCannon" not in name:
                if i in self.lifts:
                    x0, y0, x1, y1, sx, sy = self.lifts[i][:6]
                    ax, ay = self.actors[i][:2]
                    if sx == 0: x0 = x1 = ax
                    if sy == 0: y0 = y1 = ay
                    n = int(max(abs(x1 - x0), abs(y1 - y0)) // 8) + 1
                    self.paths.append((np.linspace(x0, x1, n + 1), t - FOOT - ay + np.linspace(y0, y1, n + 1), (r - l) / 2 + 20, max(abs(sx), abs(sy), 50.)))
                    if self.lifts[i][6] or self.lifts[i][7]:     # waits where it is until Claw steps on it
                        self._floor(l, r, t, SUP | SLOW)
                        a = self.cell(ax, t - FOOT)
                        for j in range(0, n + 1, 2):
                            x, y = x0 + (x1 - x0) * j / n, y0 + (y1 - y0) * j / n
                            b = self.cell(x, t - FOOT + y - ay)
                            if b != a: self.rides.append(a + b + (KJ - 1, int(max(abs(x - ax) / (abs(sx) or 1), abs(y - ay) / (abs(sy) or 1)) * 600) + 100))
                        if self.lifts[i][7]: continue            # (else it keeps going to and fro after that)
                    for j in range(n + 1):
                        dx, dy = x0 + (x1 - x0) * j / n - ax, y0 + (y1 - y0) * j / n - ay
                        self._floor(l + dx, r + dx, t + dy, SUP | SLOW)
                elif i in moving and any(q[1] == i and q[3] > t + 40 for q in bodies): pass      # (the box over a lift that carries things along)
                elif i in moving:
                    ax, ay = self.actors[i][:2]
                    for x, y in moving[i]: self._floor(l + x - ax, r + x - ax, t + y - ay, SUP | SLOW)
                    P = np.array(moving[i], float)               # one round of it, a place for every 12 steps
                    if len(P) > 10:
                        far = np.hypot(*(P - P[0]).T); back = [k for k in range(8, len(P)) if far[k] < 45 and far[k] <= far[min(k + 1, len(P) - 1)] and np.dot(P[k] - P[k - 1], P[1] - P[0]) > 0]
                        n = back[0] if back else len(P)
                        Q = np.vstack([P[:n], P[:1]]); s = np.arange(n * 12) / 12.0
                        self.loops[i] = (np.interp(s, np.arange(n + 1), Q[:, 0]), np.interp(s, np.arange(n + 1), Q[:, 1]) + t - FOOT - ay, (r - l) / 2 + 20, t - FOOT - ay)     # (a place for every step, for Claw on it)
                elif "Crumbling" in name:
                    before = self.fl.copy(); self._floor(l, r, t, SUP); self.pegs[i] = np.nonzero(self.fl != before); self.brittle |= self.fl != before
                elif "Peg" in name or "Stepping" in name:
                    before = self.fl.copy(); self._floor(l, r, t, SUP)
                    if "Stepping" in name: self.brittle |= self.fl != before
                else: self._floor(l, r, t, SUP | NODOWN)
        for x, y, name in self.actors.values():
            if name == "Base_BaseRope":                          # its end (RopeComponent.cpp): Claw hangs on it
                for dx in range(-176, 177, 8):
                    dy = -151 + (174 + 97 * (1 - (dx / 178) ** 2) ** .7)
                    self._mark(x + dx - 14, y + dy - 14, x + dx + 14, y + dy + 34, SUP | SLOW)
        for x, y, h in self.springs.values():
            cx, cy = self.cell(x, y)
            for b in range(-7, 5):
                for a in range(-2, 3):
                    if 0 <= cy + b < self.H and self.fl[cy + b, cx + a] & SUP: self.fl[cy + b, cx + a] |= SPRING; self.jump[cy + b, cx + a] = min(RISE - 1, max(h, 145) // C)
        self.fl[self.fl & SOLID > 0] = SOLID
        for px, py, hw, sp in self.paths:                        # a lift under a wall: he ducks there
            for x, y in zip(px, py):
                cx, cy = self.cell(x, y)
                if self.fl[cy, cx] & SOLID and not self.fl[cy + 2, cx] & SOLID: self.fl[cy, cx - 1:cx + 2] = SUP | SLOW
        self.fl &= 63
        for a, b, c, d, *_ in self.warp_cells():
            if 0 <= c < self.W and 0 <= d < self.H: self.fl[d, c] |= TO
            self.fl[max(b - 3, 0):b + 5, max(a - 1, 0):a + 2] |= FROM
        # near lifts, ropes and toggle pegs it matters when Claw comes, elsewhere not
        t = (self.fl & SLOW) > 0; self.toggle = np.zeros_like(t)
        for r in self.rides: t[r[3], r[2]] = True
        for x, y, name in self.actors.values():
            if "Toggle" in name: cx, cy = self.cell(x, y); t[max(cy - 4, 0):cy + 1, max(cx - 2, 0):cx + 3] = True; self.toggle[max(cy - 5, 0):max(cy - 2, 0), max(cx - 3, 0):cx + 4] = True
        c = np.pad(np.cumsum(np.cumsum(t, 0), 1), ((1, 0), (1, 0)))
        Y, X = np.ogrid[:self.H, :self.W]; a, b, l, r = np.maximum(Y - 12, 0), np.minimum(Y + 13, self.H), np.maximum(X - 14, 0), np.minimum(X + 15, self.W)
        self.timed = c[b, r] - c[a, r] - c[b, l] + c[a, l] > 0
        self.run_ups()

    def boost(self, on):
        """catnip: higher jumps from now on"""
        self.cat = bool(on); _lib.boost(int(self.cat))

    cat = False

    def _mark(self, l, t, r, b, f):
        x0, x1 = int(np.ceil((l - 8) / C)), int(np.floor((r - 8) / C))
        y0, y1 = int(np.ceil((t - 8) / C)), int(np.floor((b - 8) / C))
        self.fl[max(y0, 0):max(y1 + 1, 0), max(x0, 0):max(x1 + 1, 0)] |= f

    def _block(self, l, t, r, b, hw, feet, head=12): self._mark(l - hw + .1, t - feet + .1, r + hw - .1, b + head - .1, SOLID)

    def _floor(self, l, r, t, f, wall=False):
        y = int((t - FOOT) // C)
        if wall and 0 <= y < self.H:                             # an edge under another block is no place to stand on
            a, b = int(np.ceil((l - 8) / C)), int(np.floor((r - 8) / C))
            if self.fl[y, a] & SOLID: l += 14
            if self.fl[y, b] & SOLID: r -= 14
        x0, x1 = int(np.ceil((l - 14 - 8) / C)), int(np.floor((r + 14 - 8) / C))
        if 0 <= y < self.H and not f & SLOW: self.firm[y, max(x0, 0):max(x1 + 1, 0)] = True
        if 0 <= y < self.H: self.fl[y, max(x0, 0):max(x1 + 1, 0)] |= f; self.supy[y, max(x0, 0):max(x1 + 1, 0)] = t - FOOT

    def without(self, gone):
        gone = [i for i in gone if i in self.pegs]
        if not gone: return self.fl
        fl = self.fl.copy()
        for i in gone: fl[self.pegs[i]] &= ~np.uint8(SUP)
        return fl

    def cell(self, x, y): return int(x // C), int(y // C)

    def warp_cells(self, used=()):
        w = [v for i, v in self.warps.items() if i not in used]
        return np.array([[a // C, b // C, c // C, d // C, 0, 1000] for a, b, c, d in w] + self.rides, np.int32).reshape(-1, 6)

    def field(self, starts, forward, used=(), limit=2000000, gone=()):
        """tenths of a step for every state: from the starts (forward) or to them"""
        d = np.empty(self.W * self.H * K, np.int32)
        s = np.array(starts, np.int32); w = self.warp_cells(set(used) | set(gone))
        p = lambda a: a.ctypes.data_as(ctypes.c_void_p)
        _lib.reach(self.W, self.H, K, p(self.without(gone)), p(self.jump), len(s), p(s), len(w), p(w), int(forward), int(limit), p(d))
        return d.reshape(self.H, self.W, K)

    def run_ups(self):
        """floors long enough for the 90 steps after which Claw jumps higher"""
        sup = (self.fl & (SUP | SPRING | SOLID)) == SUP
        for flip in (0, 1):
            f = sup[:, ::-1] if flip else sup
            n = np.zeros(self.H, np.int32); out = np.zeros_like(f)
            for x in range(self.W): n = np.where(f[:, x], n + 1, 0); out[:, x] = n > 22
            self.jump[(out[:, ::-1] if flip else out) & sup] = 1

    def nearest(self, *args, **kw):
        """field(), the best state of each cell only"""
        d = self.field(*args, **kw); o = np.empty(self.W * self.H, np.int32)
        _lib.nearest(self.W * self.H, K, d.ctypes.data_as(ctypes.c_void_p), o.ctypes.data_as(ctypes.c_void_p))
        return o.reshape(self.H, self.W)

    def predict(self, field, x, y, mode, vy, run, m, w):
        out = (ctypes.c_double * 5)()
        d = ctypes.c_double; p = lambda a: a.ctypes.data_as(ctypes.c_void_p)
        rf, x0, y0, w2, h2 = (None, 0, 0, 0, 0) if not isinstance(field, RunField) else (p(field.d), field.x0, field.y0, field.w, field.h)
        _lib.predict(self.W, self.H, K, p(self.fl), p(self.supy), None if rf else p(field), rf, x0, y0, w2, h2, d(x), d(y), mode, d(vy), d(run), m["d1"], m["t1"], m["d2"], m.get("t2", 9999),
                     m["jump"], m["up"], m["steps"], int(m["stop"] != "n"), d(w), out)
        return out[4], (int(out[0] // 16), int(out[1] // 16), int(out[2]), int(out[3] // 40))

    def ride(self, x, y):
        """Claw at x, y on a lift: [(its cell later, steps until then)]"""
        for px, py, hw, _ in self.loops.values():
            d = np.where(np.abs(px - x) < hw, np.abs(py - y), 999); j = int(d.argmin())
            if d[j] < 26:
                off, n = x - px[j], len(px)
                return [(int((px[(j + k) % n] + off) // C), int(py[(j + k) % n] // C), float(k)) for k in range(0, n, 12)]
        for px, py, hw, sp in self.paths:
            d = np.where(np.abs(px - x) < hw, np.abs(py - y), 999); j = int(d.argmin())
            if d[j] < 14:
                way = (np.abs(px - px[j]) + np.abs(py - py[j])) / sp * 60; off = x - px[j]
                return [(int((a + off) // C), int(b // C), float(w)) for a, b, w in zip(px[::2], py[::2], way[::2])]
        return []

    def jumps_to_lifts(self, x, y, lifts):
        """[(steps to wait, direction, steps with it held, steps of flight, x, y, lift)]: jumps that end on a lift that goes round.
        lifts: {number: where it is now}"""
        near = [i for i in self.loops if i in lifts and abs(self.loops[i][0] - x).min() < 420 and abs(self.loops[i][1] - y).min() < 360]
        if not near: return []
        phase = {}
        for i in near:
            px, py, hw, up = self.loops[i]; lx, ly = lifts[i]; phase[i] = int(np.hypot(px - lx, py - ly - up).argmin())
        T = np.arange(0, 520, 3); X0, Y0, on = np.full(len(T), float(x)), np.full(len(T), float(y)), None
        for i in near:
            px, py, hw, up = self.loops[i]; j = phase[i]
            if abs(px[j] - x) < hw and abs(py[j] - y) < 22: on = i; X0 = x + px[(j + T) % len(px)] - px[j]; Y0 = y + py[(j + T) % len(py)] - py[j]
        t = np.arange(1, 90); rise = np.interp(t, (0, 2, 7, 12, 17, 22, 27), (0, 8, 38, 72, 108, 136, 145))
        f = t - 27.0; rise = np.where(f > 0, 145 - np.where(f < 18, .36 * f * f, 117 + 13.3 * (f - 18)), rise)
        out = []
        for i in near:
            if i == on: continue
            px, py, hw, up = self.loops[i]; n = len(px); at = (phase[i] + T[:, None] + t[None, :]) % n
            LX, LY = px[at], py[at]; Y = Y0[:, None] - rise[None, :]
            down = np.zeros_like(Y, bool); down[:, 1:] = (Y[:, :-1] <= LY[:, :-1] + 2) & (Y[:, 1:] >= LY[:, 1:]) & (t[None, 1:] > 28)
            for d, t1 in ((0, 999), (1, 999), (-1, 999), (1, 26), (-1, 26), (1, 18), (-1, 18), (1, 10), (-1, 10), (1, 36), (-1, 36)):
                X = X0[:, None] + 4.5 * d * np.minimum(t, t1)[None, :]
                hit = down & (np.abs(X - LX) < hw - 26); some = hit.any(1)
                last = -99
                for a in np.nonzero(some)[0]:
                    if T[a] - last < 24: continue
                    b = int(hit[a].argmax()); last = T[a]; out.append((int(T[a]) + 3 * int(T[a] > 0), d, t1, int(t[b]), float(X[a, b]), float(LY[a, b]), i, int(at[a, b])))
        return out

    def run_field(self, cells, x, y, gone=()):
        return RunField(self, cells, x, y, gone)

    def state(self, x, y, k=0): return (y * self.W + x) * K + k

    def near(self, x, y):
        """states for Claw at x, y (the rounding may put him in a wall: the next free cell)"""
        cx, cy = self.cell(x, y)
        for r in range(4):
            c = [(cx + a, cy + b) for a in range(-r, r + 1) for b in range(-r, r + 1)
                 if max(abs(a), abs(b)) == r and 0 <= cx + a < self.W and 0 <= cy + b < self.H and not self.fl[cy + b, cx + a] & SOLID]
            if c: return c
        return []

    def pick_cells(self, tid, pos=None):
        """cells where Claw's body touches the treasure"""
        if tid in self.box: l, t, r, b = self.box[tid]
        else: x, y = pos or self.treasure[tid]; l, t, r, b = x - 14, y - 14, x + 14, y + 14
        out = []
        for cy in range(int((t - 56) // C), int((b + 40) // C) + 1):
            for cx in range(int((l - 14) // C), int((r + 14) // C) + 1):
                px, py = cx * C + 8, cy * C + 8
                if l - 18 < px < r + 18 and t - 52 < py < b + 42 and 0 <= cx < self.W and 0 <= cy < self.H and not self.fl[cy, cx] & SOLID: out.append((cx, cy))
        return out


def _hit_cells(self, p, air=False):
    """cells where Claw's sword reaches a crate or an enemy at p"""
    x, y = p
    if air == "dive":                                    # a gull: it comes down to him
        c = [(cx, cy) for cy in range(int((y - 40) // C), int((y + 330) // C)) for cx in range(int((x - 160) // C), int((x + 160) // C) + 1)
             if 0 <= cx < self.W and 0 <= cy < self.H and self.fl[cy, cx] & SUP]
        if c: return c
    c = [(cx, cy) for cy in range(int((y - 60) // C), int((y + 40) // C) + 1) for cx in range(int((x - 80) // C), int((x + 80) // C) + 1)
            if abs(cx * C + 8 - x) > 14 and 0 <= cx < self.W and 0 <= cy < self.H and not self.fl[cy, cx] & SOLID]
    floor = [(a, b) for a, b in c if self.fl[b, a] & SUP]       # (where he can stand, if there is such a place)
    return c if air else floor or c


LevelMap.hit_cells = _hit_cells


class RunField:
    """cost to the cells with the run build-up, in a window round them and Claw (reach_run)"""
    def __init__(self, m, cells, x, y, gone=()):
        cx, cy = m.cell(x, y)
        xs, ys = [c[0] for c in cells] + [cx], [c[1] for c in cells] + [cy]
        self.x0, self.y0 = max(min(xs) - 50, 0), max(min(ys) - 24, 0)
        self.w, self.h = min(max(xs) + 50, m.W) - self.x0, min(max(ys) + 24, m.H) - self.y0
        self.ok = self.w * self.h < 60000
        if not self.ok: return
        fl = np.ascontiguousarray(m.without(gone)[self.y0:self.y0 + self.h, self.x0:self.x0 + self.w])
        self.d = np.empty(self.w * self.h * 12 * 51, np.int32)
        t = np.array([(a - self.x0, b - self.y0) for a, b in cells], np.int32); p = lambda a: a.ctypes.data_as(ctypes.c_void_p)
        _lib.reach_run(self.w, self.h, p(fl), len(t), p(t), 20000, p(self.d))
        self.v = self.d.reshape(self.h, self.w, 12, 51)

    def at(self, cx, cy, k, run):
        a, b = cx - self.x0, cy - self.y0
        if not (0 <= a < self.w and 0 <= b < self.h): return INF
        return int(self.v[b, a, min(k, 11), max(-25, min(25, int(run / 3.6))) + 25])
