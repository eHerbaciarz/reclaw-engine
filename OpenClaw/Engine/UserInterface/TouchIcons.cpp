#include "TouchIcons.h"
#include "../Graphics2D/PixelFilters.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace
{
    struct Colour { float r, g, b; };

    const Colour kSteel = { 214, 222, 232 }, kShine = { 255, 255, 255 }, kSteelDark = { 150, 162, 180 };
    const Colour kGold = { 246, 205, 86 }, kGoldDark = { 196, 146, 40 };
    const Colour kGrip = { 134, 74, 34 }, kGripDark = { 92, 46, 18 };

    // Distance to a segment; t: how far along it (0..1).
    float Segment(float x, float y, float x0, float y0, float x1, float y1, float* t = nullptr)
    {
        const float dx = x1 - x0, dy = y1 - y0;
        const float k = std::min(1.0f, std::max(0.0f, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)));
        if (t) *t = k;
        return std::hypot(x - x0 - k * dx, y - y0 - k * dy);
    }

    // All shapes: x right, y down, the square is -1..1. True = something is there.
    bool SwordAt(float x, float y, Colour& c)
    {
        // u along the sword (hilt lower left, point upper right), v across it
        const float s = 0.70710678f;
        const float u = (x - y) * s, v = (x + y) * s;

        // knuckle guard: a gold bow from the crossguard to the pommel
        {
            const float du = (u + 0.80f) / 0.33f, dv = (v - 0.06f) / 0.33f;
            const float d = std::hypot(du, dv);
            if (v > 0.06f && d > 0.78f && d < 1.06f) { c = d > 0.95f ? kGoldDark : kGold; return true; }
        }
        // crossguard
        if (Segment(u, v, -0.47f, -0.27f, -0.47f, 0.33f) < 0.075f) { c = u > -0.45f ? kGold : kGoldDark; return true; }
        // pommel
        if (std::hypot(u + 1.10f, v) < 0.115f) { c = kGold; return true; }
        // grip, wound with wire
        if (u > -1.08f && u < -0.47f && std::fabs(v) < 0.085f)
        {
            c = std::fmod(u + v * 0.6f + 4.0f, 0.13f) < 0.05f ? kGripDark : kGrip;
            return true;
        }
        // curved blade, wider before the point
        if (u >= -0.47f && u < 1.22f)
        {
            const float k = (u + 0.47f) / 1.69f;                       // 0 guard .. 1 point
            const float mid = 0.20f * (4.0f * k * (1.0f - k)) - 0.10f * k; // the curve
            float half = 0.115f + 0.045f * std::sin(k * 3.14159f);
            if (k > 0.74f) half *= std::sqrt(std::max(0.0f, 1.0f - (k - 0.74f) / 0.26f));
            const float w = v - mid;
            if (std::fabs(w) < half)
            {
                c = w > half * 0.35f ? kShine : (w < -half * 0.45f ? kSteelDark : kSteel);
                return true;
            }
        }
        return false;
    }

    bool ArrowsAt(float x, float y, Colour& c)
    {
        // two arcs going round clockwise, each ending in an arrowhead
        for (int i = 0; i < 2; ++i)
        {
            const float px = i ? -x : x, py = i ? -y : y;              // the second: turned by 180
            const float r = std::hypot(px, py);
            float a = std::atan2(py, px) * 57.29578f;                  // 0 right, 90 down
            if (a > -152.0f && a < -48.0f && std::fabs(r - 0.82f) < 0.065f) { c = kGold; return true; }
            // the head: a triangle at -50 degrees pointing clockwise
            const float ha = -50.0f / 57.29578f;
            const float cx = 0.82f * std::cos(ha), cy = 0.82f * std::sin(ha);
            const float tx = -std::sin(ha), ty = std::cos(ha);         // the way round
            const float along = (px - cx) * tx + (py - cy) * ty;
            const float across = (px - cx) * std::cos(ha) + (py - cy) * std::sin(ha);
            if (along > 0.0f && along < 0.36f && std::fabs(across) < 0.20f * (1.0f - along / 0.36f)) { c = kGold; return true; }
        }
        return false;
    }

    bool GlassAt(float x, float y, bool plus, Colour& c)
    {
        const float cx = -0.17f, cy = -0.17f;
        const float d = std::hypot(x - cx, y - cy);
        const float bar = 0.30f, thick = 0.085f;
        if (std::fabs(x - cx) < bar && std::fabs(y - cy) < thick) { c = kShine; return true; }
        if (plus && std::fabs(y - cy) < bar && std::fabs(x - cx) < thick) { c = kShine; return true; }
        if (d > 0.50f && d < 0.65f) { c = kGold; return true; }
        if (Segment(x, y, 0.34f, 0.34f, 0.74f, 0.74f) < 0.11f) { c = kGoldDark; return true; }
        return false;
    }

    bool At(TouchIcons::Icon icon, float x, float y, Colour& c)
    {
        switch (icon)
        {
            case TouchIcons::Sword: return SwordAt(x * 1.24f, y * 1.24f, c);
            case TouchIcons::SwapArrows: return ArrowsAt(x * 1.08f, y * 1.08f, c);
            case TouchIcons::ZoomOut: return GlassAt(x, y, false, c);
            case TouchIcons::ZoomIn: return GlassAt(x, y, true, c);
            default: return false;
        }
    }
}

namespace TouchIcons
{
    std::vector<uint8_t> Draw(Icon icon, int size)
    {
        std::vector<uint8_t> out((size_t)size * size * 4, 0);
        const int kSub = 3;                     // 3x3 samples a pixel
        const float kOutline = 0.055f;          // dark rim round every shape
        float ox[12], oy[12];
        for (int i = 0; i < 12; ++i)
        {
            ox[i] = kOutline * std::cos(i * 0.5235988f);
            oy[i] = kOutline * std::sin(i * 0.5235988f);
        }
        for (int py = 0; py < size; ++py)
        {
            for (int px = 0; px < size; ++px)
            {
                float r = 0, g = 0, b = 0, a = 0;
                for (int s = 0; s < kSub * kSub; ++s)
                {
                    const float x = (px + (s % kSub + 0.5f) / kSub) / size * 2.0f - 1.0f;
                    const float y = (py + (s / kSub + 0.5f) / kSub) / size * 2.0f - 1.0f;
                    Colour c = { 0, 0, 0 };
                    if (At(icon, x, y, c)) { r += c.r; g += c.g; b += c.b; a += 1.0f; continue; }
                    Colour unused;
                    for (int i = 0; i < 12; ++i)
                    {
                        if (!At(icon, x + ox[i], y + oy[i], unused)) continue;
                        r += 24; g += 14; b += 8; a += 1.0f;
                        break;
                    }
                }
                if (a <= 0.0f) continue;
                uint8_t* p = &out[((size_t)py * size + px) * 4];
                p[0] = (uint8_t)(r / a);
                p[1] = (uint8_t)(g / a);
                p[2] = (uint8_t)(b / a);
                p[3] = (uint8_t)(255.0f * a / (kSub * kSub));
            }
        }
        return out;
    }

    // A game picture made into a button's: edges smoothed, turned by `turn`
    // (radians, counterclockwise), the point centreX, centreY in the middle and
    // `half` of the picture's pixels to each side of it, outlined, cut to a circle.
    static std::vector<uint8_t> Compose(const uint32_t* argb, int w, int h, int size,
                                        float centreX, float centreY, float half, float turn)
    {
        std::vector<uint8_t> out((size_t)size * size * 4, 0);

        // 4 times bigger, with smooth edges
        std::vector<uint32_t> twice, big;
        PixelFilters::Upscale2x(PixelFilters::Xbr2x, argb, w, h, twice);
        PixelFilters::Upscale2x(PixelFilters::Xbr2x, twice.data(), w * 2, h * 2, big);
        const int bw = w * 4, bh = h * 4;

        half *= 4.0f;
        const float ca = std::cos(turn), sa = std::sin(turn);

        // premultiplied, 3x3 samples a pixel
        std::vector<float> px((size_t)size * size * 4, 0.0f);
        const int kSub = 3;
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                float* p = &px[((size_t)y * size + x) * 4];
                for (int s = 0; s < kSub * kSub; ++s)
                {
                    const float dx = ((x + (s % kSub + 0.5f) / kSub) / size * 2.0f - 1.0f) * half;
                    const float dy = ((y + (s / kSub + 0.5f) / kSub) / size * 2.0f - 1.0f) * half;
                    const int sx = (int)std::floor(centreX * 4.0f + dx * ca - dy * sa);
                    const int sy = (int)std::floor(centreY * 4.0f + dx * sa + dy * ca);
                    if (sx < 0 || sy < 0 || sx >= bw || sy >= bh) continue;
                    const uint32_t c = big[(size_t)sy * bw + sx];
                    const float a = (c >> 24) / 255.0f / (kSub * kSub);
                    p[0] += ((c >> 16) & 255) * a;
                    p[1] += ((c >> 8) & 255) * a;
                    p[2] += (c & 255) * a;
                    p[3] += a;
                }
            }
        }

        const int rim = std::max(1, size / 80);      // the dark outline's width
        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                float edge = 0.0f;
                for (int oy = -rim; oy <= rim; ++oy)
                    for (int ox = -rim; ox <= rim; ++ox)
                    {
                        if (ox * ox + oy * oy > rim * rim + 1) continue;
                        const int nx = x + ox, ny = y + oy;
                        if (nx >= 0 && ny >= 0 && nx < size && ny < size) edge = std::max(edge, px[((size_t)ny * size + nx) * 4 + 3]);
                    }
                const float r = std::hypot(x + 0.5f - size / 2.0f, y + 0.5f - size / 2.0f);
                const float circle = std::min(1.0f, std::max(0.0f, size / 2.0f - r));
                const float* p = &px[((size_t)y * size + x) * 4];
                const float a = p[3] + edge * (1.0f - p[3]);
                if (a <= 0.0f || circle <= 0.0f) continue;
                const float under = edge * (1.0f - p[3]);
                uint8_t* q = &out[((size_t)y * size + x) * 4];
                q[0] = (uint8_t)std::min(255.0f, (p[0] + 24 * under) / a);
                q[1] = (uint8_t)std::min(255.0f, (p[1] + 14 * under) / a);
                q[2] = (uint8_t)std::min(255.0f, (p[2] + 8 * under) / a);
                q[3] = (uint8_t)(255.0f * std::min(1.0f, a) * circle);
            }
        }
        return out;
    }

    std::vector<uint8_t> CloseUp(const uint32_t* argb, int w, int h, int size)
    {
        if (!argb || w <= 0 || h <= 0) return std::vector<uint8_t>((size_t)size * size * 4, 0);
        // Claw from the waist up, the blade (level, across the middle) to its point
        return Compose(argb, w, h, size, w * 0.625f, h * 0.44f, w * 0.405f, 0.0f);
    }

    std::vector<uint8_t> Weapon(const uint32_t* argb, int w, int h, int size)
    {
        std::vector<uint8_t> none((size_t)size * size * 4, 0);
        if (!argb || w <= 0 || h <= 0) return none;
        std::vector<uint32_t> px(argb, argb + (size_t)w * h);

        // The yellow plate for the number: its three colours (face, light and
        // dark rim), as far as they can be reached from the picture's edges - the
        // weapons have a black line round them. (See-through pixels: alpha 0 or 1.)
        std::vector<int> todo;
        auto plate = [&](int i)
        {
            if ((px[i] >> 24) < 128) return true;
            const int cr = (px[i] >> 16) & 255, cg = (px[i] >> 8) & 255, cb = px[i] & 255;
            static const int kPlate[3][3] = { { 243, 195, 77 }, { 253, 253, 174 }, { 85, 57, 19 } };
            for (const int* c : kPlate)
                if (std::abs(cr - c[0]) + std::abs(cg - c[1]) + std::abs(cb - c[2]) < 24) return true;
            return false;
        };
        std::vector<uint8_t> seen((size_t)w * h, 0);
        auto visit = [&](int x, int y)
        {
            if (x < 0 || y < 0 || x >= w || y >= h) return;
            const int i = y * w + x;
            if (seen[i] || !plate(i)) return;
            seen[i] = 1;
            todo.push_back(i);
        };
        for (int x = 0; x < w; ++x) { visit(x, 0); visit(x, h - 1); }
        for (int y = 0; y < h; ++y) { visit(0, y); visit(w - 1, y); }
        while (!todo.empty())
        {
            const int i = todo.back(), x = i % w, y = i / w;
            todo.pop_back();
            px[i] = 0;
            visit(x - 1, y); visit(x + 1, y); visit(x, y - 1); visit(x, y + 1);
        }

        // what is left (nothing of the weapons is in the left third)
        int x0 = w, y0 = h, x1 = -1, y1 = -1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                if (x < w / 3) px[y * w + x] = 0;
                if ((px[y * w + x] >> 24) < 128) continue;
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
        if (x1 < x0) return none;
        const float bw = x1 - x0 + 1.0f, bh = y1 - y0 + 1.0f;
        return Compose(px.data(), w, h, size, x0 + bw / 2.0f, y0 + bh / 2.0f, std::hypot(bw, bh) / 2.0f * 1.04f, 0.0f);
    }
}
