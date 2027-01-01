// Standalone: c++ -std=c++14 tests/low_memory.cpp -o low_memory
// This standalone program always validates the decoded pixels, including in release mode.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../OpenClaw/Engine/Graphics2D/RopeAtlas.h"
#include "../OpenClaw/Engine/GameApp/LevelCoin.h"
#include "../OpenClaw/Engine/Actor/Components/CompactTileList.h"
#include <cassert>
#include <cstdio>

struct Pixel { unsigned char r, g, b, a; };
static int check(int w, int h, std::vector<Pixel>& frame)
{
    std::vector<RopeAtlas::Strip> strips;
    std::vector<Pixel> atlas;
    int pitch, lines;
    if (!RopeAtlas::Pack(frame.data(), w, h, strips, atlas, pitch, lines)) return 0;
    assert(pitch % 16 == 0 && lines % 8 == 0 && pitch <= 512 && lines <= 512);
    assert(atlas.size() == size_t(pitch * lines));
    for (bool mirror : {false, true})
    {
        std::vector<Pixel> decoded(w * h);
        for (auto s : strips)
        {
            assert(s.u >= 1 && s.v >= 1 && s.u + s.w < pitch && s.v + s.h < lines);
            for (int j = 0; j < s.h; j++)
                for (int i = 0; i < s.w; i++)
                {
                    int x = mirror ? w - s.x - s.w + i : s.x + i;
                    decoded[(s.y+j)*w+x] = atlas[(s.v+j)*pitch+s.u+(mirror ? s.w-1-i : i)];
                }
        }
        for (int j = 0; j < h; ++j)
            for (int i = 0; i < w; ++i)
            {
                auto src = frame[j*w+(mirror ? w-1-i : i)];
                auto dst = decoded[j*w+i];
                assert((src.a >= 128) == (dst.a >= 128));
                if (src.a >= 128) assert(src.r == dst.r && src.g == dst.g && src.b == dst.b);
            }
    }
    return pitch * lines;
}
int main(int argc, char** argv)
{
    for (int size : {0, 3, 8191, 8192, 8193, 225000})
    {
        int palette[3] = {};
        CompactTileList<int> flat, mixed;
        flat.reserve(size);
        mixed.reserve(size);
        auto pixel = [&](int i) -> int* {
            return (i / 91) % 4 ? nullptr : &palette[i % 3];
        };
        for (int i = 0; i < size; ++i)
        {
            flat.push_back(nullptr);
            mixed.push_back(pixel(i));
        }
        flat.shrink_to_fit();
        mixed.shrink_to_fit();
        assert(flat.empty() == (size == 0));
        if (size >= 8192) assert(flat.Bytes() < (size_t)size / 4);
        for (int i = 0; i < size; ++i)
        {
            assert(flat[i] == nullptr);
            assert(mixed[i] == pixel(i));
        }
    }

    LevelCoin c{100, 120, 0, 0, 0};
    assert(c.InRange(996, 760, 896, 640));
    assert(!c.InRange(997, 760, 896, 640));
    assert(c.InRange(997, 760, 1152, 896));
    assert(!c.InRange(-1500, 760, 1152, 896));
    for (int h : {33, 127, 256, 511, 512})
    {
        std::vector<Pixel> f(256*h, Pixel{0,0,0,1}); // PID transparent runs have alpha 1
        assert(!check(256,h,f));
        for (int i=0; i<h; ++i)
            if (i/16!=1) f[i*256+(i%256)] = Pixel{(unsigned char)i,3,7,255};
        assert(check(256,h,f));
        for (auto& p : f) p.a = 255;
        assert(!check(256,h,f));
    }
    // Optional raw RGBA frames for testing a local archive. Never ship source images.
    if (argc > 1)
    {
        FILE* file = std::fopen(argv[1], "rb");
        assert(file);
        int wh[2];
        while (std::fread(wh, sizeof(int), 2, file)==2)
        {
            assert(wh[0]>0 && wh[0]<=512 && wh[1]>0 && wh[1]<=512);
            std::vector<Pixel> f(wh[0]*wh[1]);
            if (std::fread(f.data(),sizeof(Pixel),f.size(),file) != f.size()) return 2;
            std::printf("%d\n",check(wh[0],wh[1],f));
        }
        std::fclose(file);
    }
    return 0;
}
