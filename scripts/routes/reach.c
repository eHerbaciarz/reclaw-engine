// Cost to get from every place of a level to a target, on a 16 px grid with a
// simple model of Claw's moves (walk, jump, fall, ladder, lift, warp). Only a
// guide for find_route.py: the moves themselves are tried in the running game.
//   gcc -O3 -shared -fPIC reach.c -o reach.so
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { SOLID = 1, SUP = 2, LAD = 4, NODOWN = 8, SPRING = 16, SLOW = 32, FROM = 64, TO = 128 };
static int KJ = 9;          // cells a jump rises (12 with catnip)
static double JH = 145;
void boost(int on) { KJ = on ? 12 : 9; JH = on ? 195 : 145; }
#define RING 4096
typedef struct { int n, cap; int *v; } Bucket;
static __thread Bucket ring[RING];         // (two threads may ask at a time)
static void put(int c, int s) { Bucket *b = &ring[c & (RING - 1)]; if (b->n == b->cap) { b->cap = b->cap ? b->cap * 2 : 256; b->v = realloc(b->v, sizeof(int) * b->cap); } b->v[b->n++] = s; }
// How far to the side he gets in each 16 px of a fall and how long they take (tenths of a step): he falls
// .62 px/step faster with each step, up to 17, and moves 4.5 px/step to the side; from the 16th on again and again.
#define RISE 40              // levels of "height left to rise" (0: on the ground, or at the top of the jump)
#define FALL 19              // levels of "cells fallen", after these
static const int SF[FALL] = { 2, 1, 1, 0, 1, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0 };
static const int TF[FALL] = { 72, 30, 23, 19, 17, 16, 15, 13, 12, 12, 11, 11, 10, 10, 10, 9, 9, 9, 9 };
#define SR1(k) ((k) > 12 ? (k) % 3 == 1 : (k) % 3 != 0)       // rising 6.8 px/step (13 from a spring)
// Costs in tenths of a step. dir 0: from each state TO the targets, 1: FROM the start states.
// flags[W*H], K = RISE + FALL levels, dist[W*H*K]. warps: x, y, x2, y2 cells, height left
// there, cost (a warp - a jump from below will do - or a ride on a lift that waits for Claw); FROM / TO mark their cells.
int reach(int W, int H, int K, const uint8_t *fl, const uint8_t *jump, int nt, const int *targets, int nw, const int *warps, int dir, int limit, int32_t *dist)
{
    const int N = W * H * K;
    for (int i = 0; i < N; ++i) dist[i] = 0x3fffffff;
    for (int i = 0; i < RING; ++i) ring[i].n = 0;
    int left = 0, seen = 0;
#define REL(c2, s2) do { int cc = (c2), ss = (s2); if (cc < dist[ss]) { dist[ss] = cc; put(cc, ss); ++left; } } while (0)
#define ST(xx, yy, kk) (((yy) * W + (xx)) * K + (kk))
#define OK(xx, yy) ((xx) >= 0 && (yy) >= 0 && (xx) < W && (yy) < H && !(fl[(yy) * W + (xx)] & SOLID))
    for (int i = 0; i < nt; ++i) REL(0, targets[i]);
    for (int c = 0; left > 0 && c <= limit; ++c)
    {
        Bucket *b = &ring[c & (RING - 1)];
        for (int q = 0; q < b->n; ++q)
        {
            const int s = b->v[q]; --left;
            if (dist[s] != c) continue;
            ++seen;
            const int k = s % K, cell = s / K, x = cell % W, y = cell / W;
            const int f = fl[cell];
            const int top = (f & SPRING) ? jump[cell] : KJ, supc = (f & SLOW) ? 700 : 20, falls = k >= RISE;
            const int runup = (f & (SUP | SPRING)) == SUP && jump[cell];
            if (dir)
            {
                if (falls && (f & (SUP | LAD))) REL(c, ST(x, y, 0));                    // (lands)
                if (!falls)
                {
                    if (k > 0) REL(c, s - 1);
                    if ((f & (SUP | LAD)) && k < top) { REL(c + supc, ST(x, y, top - 1)); REL(c + supc + 600, ST(x, y, top)); }
                    if (runup && k <= top) REL(c + supc + 1200, ST(x, y, top + 1));
                    if ((f & SUP) && k == 0) for (int d = -1; d <= 1; d += 2) if (OK(x + d, y)) REL(c + 36, ST(x + d, y, 0));
                    if (k > 0) for (int d = -SR1(k); d <= SR1(k); ++d) if (OK(x + d, y - 1)) REL(c + 27, ST(x + d, y - 1, k - 1));
                    if ((f & LAD) && k == 0) for (int d = -1; d <= 1; d += 2) if (OK(x, y + d) && (d > 0 || (fl[cell + d * W] & (LAD | SUP)))) REL(c + 50, ST(x, y + d, 0));
                }
                if ((k == 0 || falls) && !(f & NODOWN))
                {
                    int n = falls ? k - RISE + 1 : 0; if (n == FALL) n = FALL - 4;      // (n: the cell that comes now)
                    for (int d = -SF[n]; d <= SF[n]; ++d) if (OK(x + d, y + 1) && (abs(d) < 2 || OK(x + d / 2, y + 1))) REL(c + TF[n], ST(x + d, y + 1, RISE + n));
                }
                if ((k == 0 || falls) && (f & FROM)) for (int w = 0; w < nw; ++w) { const int *v = warps + w * 6; if (abs(v[0] - x) < 2 && y - v[1] >= (v[4] ? -2 : -3) && y - v[1] <= (v[4] ? 2 : 4) && OK(v[2], v[3])) REL(c + v[5], ST(v[2], v[3], v[4])); }
            }
            else
            {
                if (k == 0 && (f & (SUP | LAD))) for (int j = RISE; j < K; ++j) REL(c, ST(x, y, j));
                if (!falls)
                {
                    if (k + 1 < RISE) REL(c, s + 1);
                    if ((f & (SUP | LAD)) && (k == top || k == top - 1)) REL(c + supc + (k == top ? 600 : 0), ST(x, y, 0));     // (the last 16 px only just)
                    if (runup && k == top + 1) REL(c + supc + 1200, ST(x, y, 0));
                    if (k == 0) for (int d = -1; d <= 1; d += 2) if (OK(x + d, y) && (fl[cell + d] & SUP)) REL(c + 36, ST(x + d, y, 0));
                    if (k + 1 < RISE) for (int d = -SR1(k + 1); d <= SR1(k + 1); ++d) if (OK(x + d, y + 1)) REL(c + 27, ST(x + d, y + 1, k + 1));
                    if (k == 0) for (int d = -1; d <= 1; d += 2) if (OK(x, y + d) && (fl[cell + d * W] & LAD) && (d < 0 || (f & (LAD | SUP)))) REL(c + 50, ST(x, y + d, 0));
                }
                else
                {
                    const int n = k - RISE;                                             // (the cell that he just fell)
                    for (int d = -SF[n]; d <= SF[n]; ++d) if (OK(x + d, y - 1) && (abs(d) < 2 || OK(x + d / 2, y)) && !(fl[cell - W + d] & NODOWN))
                    {
                        REL(c + TF[n], ST(x + d, y - 1, n ? k - 1 : 0));
                        if (n == FALL - 4) REL(c + TF[n], ST(x + d, y - 1, K - 1));
                    }
                }
                if (f & TO) for (int w = 0; w < nw; ++w)
                {
                    const int *v = warps + w * 6;
                    if (v[2] != x || v[3] != y || v[4] != k) continue;
                    for (int dy = v[4] ? -2 : -3; dy <= (v[4] ? 2 : 4); ++dy) for (int dx = -1; dx <= 1; ++dx) if (OK(v[0] + dx, v[1] + dy))
                    {
                        REL(c + v[5], ST(v[0] + dx, v[1] + dy, 0));
                        for (int j = RISE; j < K; ++j) REL(c + v[5], ST(v[0] + dx, v[1] + dy, j));
                    }
                }
            }
        }
        b->n = 0;
    }
    return seen;
}

// The same with the run build-up, only to the targets and in a window: after 90
// steps on the ground with one direction held Claw jumps 2 cells higher.
// r: -RM..RM cells run (sign: direction). Slower, for places reach() finds but the game does not.
#define RM 25
#define KR 12
int reach_run(int W, int H, const uint8_t *fl, int nt, const int *txy, int limit, int32_t *dist)
{
    const int R = 2 * RM + 1, N = W * H * KR * R;
    for (int i = 0; i < N; ++i) dist[i] = 0x3fffffff;
    for (int i = 0; i < RING; ++i) ring[i].n = 0;
    int left = 0, seen = 0;
#define SR(xx, yy, kk, rr) ((((yy) * W + (xx)) * KR + (kk)) * R + (rr) + RM)
    for (int i = 0; i < nt; ++i) for (int k = 0; k < KR; ++k) for (int r = -RM; r <= RM; ++r) REL(0, SR(txy[2 * i], txy[2 * i + 1], k, r));
    for (int c = 0; left > 0 && c <= limit; ++c)
    {
        Bucket *b = &ring[c & (RING - 1)];
        for (int q = 0; q < b->n; ++q)
        {
            const int s = b->v[q]; --left;
            if (dist[s] != c) continue;
            ++seen;
            const int r = s % R - RM, k = s / R % KR, cell = s / R / KR, x = cell % W, y = cell / W, d = r > 0 ? 1 : r < 0 ? -1 : 0;
            const int f = fl[cell];
            const int supc = (f & SLOW) ? 700 : 20;
            if (k + 1 < KR) REL(c, SR(x, y, k + 1, r));
            if (r >= 0 && r < RM) REL(c, SR(x, y, k, r + 1));
            if (r <= 0 && r > -RM) REL(c, SR(x, y, k, r - 1));
            if (f & (SUP | LAD))
            {
                if (abs(r) == RM && k == 10) REL(c + supc, SR(x, y, 0, r));
                else if (k == 8 || k == 9) REL(c + supc + (k == 9 ? 2500 : 0), SR(x, y, 0, r));
            }
            if (k == 0 && d)
            {
                if (OK(x - d, y) && (fl[cell - d] & SUP)) { REL(c + 36, SR(x - d, y, 0, r - d)); if (abs(r) == RM) REL(c + 30, SR(x - d, y, 0, r)); }
                if ((f & SUP) && !OK(x + d, y)) REL(c + 36, SR(x, y, 0, r - d));
            }
            for (int e = -1; e <= 1; ++e)
            {
                if (d && e == -d) continue;                 // (moving the other way: no run left)
                if (k + 1 < KR && OK(x - e, y + 1)) REL(c + (e ? 40 : 27), SR(x - e, y + 1, k + 1, r));
                if (k == 0 && OK(x - e, y - 1) && !(fl[cell - W - e] & NODOWN)) REL(c + (e ? 40 : 20), SR(x - e, y - 1, 0, r));
            }
            if (k == 0 && r == 0) for (int e = -1; e <= 1; e += 2) if (OK(x, y + e) && (fl[cell + e * W] & LAD) && (e < 0 || (f & (LAD | SUP)))) REL(c + 50, SR(x, y + e, 0, 0));
        }
        b->n = 0;
    }
    return seen;
}

// Rough guess of one move, to try the promising ones first. mode: 0 ground, 1 ladder, 2 air.
// d1 until step t1, then d2; jump: steps Space is held (0: none), up: -1 Up held, 1 Down held.
// field: reach() cost to the target. out: x, y, mode, steps, best (tenths: steps + w * cost left) on the way.
// run: steps of run build-up (sign: direction). runf: a reach_run() field of the window x0, y0, w2, h2 instead of field.
void predict(int W, int H, int K, const uint8_t *fl, const float *supy, const int32_t *field, const int32_t *runf, int x0, int yw, int w2, int h2, double x, double y, int mode, double vy, double run,
             int d1, int t1, int d2, int t2, int jump, int up, int steps, int stopg, double w, double *out)
{
#define CX ((int)(x / 16))
#define CY ((int)(y / 16))
#define F(xx, yy) (((xx) < 0 || (yy) < 0 || (int)((xx) / 16) >= W || (int)((yy) / 16) >= H) ? SOLID : fl[(int)((yy) / 16) * W + (int)((xx) / 16)])
    double best = 1e18, endcost = 0x3fffffff, fall = 0, y0 = y; int t = 0, left = 0, rise = 0, k = 0, caught = 0; double up_speed = 6.8;
    if (jump) { rise = 1; mode = 2; y0 = y; }
    else if (mode == 2 && vy < -7) { rise = 1; y0 = y - 240; jump = 24; up_speed = 13; }     // thrown by a spring
    else if (mode == 2 && vy < 0) { rise = 1; y0 = y + 60; jump = 24; }
    for (t = 1; t <= steps; ++t)
    {
        const int d = t <= t1 ? d1 : t <= t2 ? d2 : 0;
        if (d && run * d < 0) run = 0;
        if (mode == 0) { if (d) run += d; else run = 0; }
        if (mode == 1) run = 0;
        const double nx = x + (mode == 0 && fabs(run) >= 90 ? 5.53 : 4.5) * d;
        if (d && mode != 1 && !(F(nx, y) & SOLID)) x = nx;
        if (mode == 0)
        {
            if (up && (F(x, y) & LAD) && !d) { mode = 1; }
            else if (up > 0 && (F(x, y + 24) & LAD) && !d) { mode = 1; y += 8; }
            else if (!(F(x, y) & (SUP | LAD)) && !(F(x, y + 15) & SUP)) { mode = 2; rise = 0; fall = 0; }
        }
        else if (mode == 1)
        {
            left = 1;
            if (up)
            {
                const double ny = y + 4.0 * up;
                if (F(x, ny) & SOLID) { if (up > 0) mode = 0; }
                else if (!(F(x, ny) & LAD)) { if (up < 0) mode = 0; else { mode = 2; rise = 0; fall = 0; y = ny; } }
                else y = ny;
            }
        }
        if (mode == 2)
        {
            left = 1;
            if (up < 0 && (F(x, y) & LAD) && t > 4) { mode = 1; if (stopg) caught = 1; }
            else if (rise)
            {
                const double top = y0 - (jump >= 20 ? (JH < 150 && fabs(run) >= 90 ? 170 : JH) : 40 + 5.2 * jump);
                y -= up_speed;
                if (F(x, y) & SOLID) { y += up_speed; rise = 0; fall = 0; }
                else if (y <= top) { y = top; rise = 0; fall = 0; }
            }
            else
            {
                fall += 1;
                double dy = .62 * fall; if (dy > 17) dy = 17;
                double ny = y + dy; int land = 0;
                for (int c = (int)(y / 16); c <= (int)(ny / 16) && !land; ++c)
                {
                    if (c < 0 || c >= H) continue;
                    const int i = c * W + CX;
                    if ((fl[i] & SUP) && supy[i] >= y - 1 && supy[i] <= ny) { y = supy[i]; mode = 0; land = 1; }
                }
                if (!land) { if (F(x, ny) & SOLID) mode = 3; else y = ny; }
                if (mode == 3) break;
            }
        }
        const int cx = CX, cy = CY;
        if (cx < 0 || cy < 0 || cx >= W || cy >= H) { mode = 3; break; }
        k = (mode == 2 && rise) ? (int)((y - (y0 - JH)) / 16) : 0; if (k > (up_speed > 7 && !runf ? RISE - 1 : KJ)) k = up_speed > 7 && !runf ? RISE - 1 : KJ; if (k < 0) k = 0;
        if (mode == 2 && !rise && !runf) { const int n = (int)(.31 * fall * fall / 16); k = n < 1 ? 0 : RISE + (n > 15 ? 15 : n - 1); }
        if (runf)
        {
            const int rx = cx - x0, ry = cy - yw; int r = (int)(run / 3.6); if (r > RM) r = RM; if (r < -RM) r = -RM;
            const int32_t *f2 = runf;
            endcost = rx < 0 || ry < 0 || rx >= w2 || ry >= h2 ? 0x3fffffff : f2[((ry * w2 + rx) * KR + k) * (2 * RM + 1) + r + RM];
        }
        else endcost = field[(cy * W + cx) * K + k];
        if (t * 10 + w * endcost < best && (endcost == 0 || mode != 2)) best = t * 10 + w * endcost;
        if (endcost == 0) { best -= 200; break; }
        if (caught || (stopg && left && mode == 0)) break;
    }
    if (mode == 2 && best > 1e17) best = t * 10 + w * endcost + 100;
    if (mode == 3) best += 3000;
    out[0] = x; out[1] = y; out[2] = mode; out[3] = t; out[4] = best;
}

// the nearest of the K states of each cell
void nearest(int n, int K, const int32_t *d, int32_t *out)
{
    for (int i = 0; i < n; ++i, d += K) { int32_t m = d[0]; for (int k = 1; k < K; ++k) m = d[k] < m ? d[k] : m; out[i] = m; }
}
