#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

// Each row of the atlas contains one or more horizontal strips. The extra
// texel at each edge is sampled from the original frame for linear filtering.
namespace RopeAtlas
{
    struct Strip
    {
        int16_t x, y, w, h, u, v;
    };

    template<class Pixel>
    bool Pack(const Pixel* src, int width, int height, std::vector<Strip>& strips,
              std::vector<Pixel>& pixels, int& atlasW, int& atlasH)
    {
        if (!src || width < 1 || height < 1 || width > 512 || height > 512) return false;
        strips.clear();
        const int rows = 16;
        int widest = 0;
        for (int y = 0; y < height; y += rows)
        {
            const int h = std::min(rows, height - y);
            int left = width, right = -1;
            for (int j = y; j < y + h; ++j)
                for (int x = 0; x < width; ++x)
                    if (src[j * width + x].a >= 128)
                    {
                        left = std::min(left, x);
                        right = std::max(right, x);
                    }
            if (left > right) continue;
            const int w = right - left + 1;
            strips.push_back(Strip{ (int16_t)left, (int16_t)y, (int16_t)w, (int16_t)h, 0, 0 });
            widest = std::max(widest, w + 2);
        }
        if (strips.empty()) return false;
        int best = width * height;
        atlasW = atlasH = 0;
        // Multiples of 16 pixels also meet the PSP swizzle pitch requirement.
        for (int pitch = (widest + 15) & ~15; pitch <= 512; pitch += 16)
        {
            int u = 0, v = 0;
            for (const Strip& s : strips)
            {
                if (u + s.w + 2 > pitch) { u = 0; v += rows + 2; }
                u += s.w + 2;
            }
            const int lines = (v + rows + 2 + 7) & ~7;
            if (lines <= 512 && pitch * lines < best)
            {
                best = pitch * lines;
                atlasW = pitch;
                atlasH = lines;
            }
        }
        if (!atlasW || best * 4 > width * height * 3) return false;
        pixels.assign(best, Pixel{});
        int u = 0, v = 0;
        for (Strip& s : strips)
        {
            if (u + s.w + 2 > atlasW) { u = 0; v += rows + 2; }
            s.u = (int16_t)(u + 1);
            s.v = (int16_t)(v + 1);
            for (int dy = -1; dy <= s.h; ++dy)
            {
                const int y = std::max(0, std::min(height - 1, s.y + dy));
                const Pixel* row = src + width * y;
                Pixel* dst = pixels.data() + atlasW * (s.v + dy) + s.u;
                std::copy(row + s.x, row + s.x + s.w, dst);
                dst[-1] = row[std::max(0, s.x - 1)];
                dst[s.w] = row[std::min(width - 1, s.x + s.w)];
            }
            u += s.w + 2;
        }
        return true;
    }
}
