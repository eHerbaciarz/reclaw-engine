// c++ -std=c++14 -DRECLAW_LOWMEM tests/wwd_stream.cpp libwap/{WwdFile,Miniz,Util}.cpp -o test-wwd
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../libwap/libwap.h"
#include "../libwap/Miniz.h"
#include <cassert>
#include <vector>

// The standalone test reads memory only.
char* WAP_GetRezFileData(RezFile*) { return nullptr; }
RezFile* WAP_GetRezFileFromRezArchive(RezArchive*, const char*) { return nullptr; }

static void put(std::vector<char>& data, size_t offset, uint32_t v)
{
    for (unsigned i = 0; i < 4; ++i) data.at(offset + i) = char(v >> (8 * i));
}

static void testGrid(bool descriptionsFirst)
{
    const unsigned header = 1524, grid = header + 16383, count = 16385;
    // The loader reads descriptions last, even if they precede a large grid.
    const unsigned end = grid + 4 * count;
    const unsigned desc = descriptionsFirst ? header + 160 : end;
    std::vector<char> raw(end + 32);
    put(raw, 0, header);
    put(raw, 732, 1);
    put(raw, 736, header);
    put(raw, 740, desc);
    put(raw, 744, raw.size() - header);
    put(raw, header, 160);
    put(raw, header + 8, WAP_PLANE_FLAG_MAIN_PLANE);
    put(raw, header + 96, count);
    put(raw, header + 100, 1);
    put(raw, header + 132, grid);
    for (unsigned i = 0; i < count; ++i) put(raw, grid + 4 * i, i);
    put(raw, desc, 32);

    std::vector<char> packed(raw.begin(), raw.begin() + header);
    put(packed, 8, 2);
    mz_ulong n = mz_compressBound(raw.size() - header);
    packed.resize(header + n);
    assert(mz_compress((unsigned char*)&packed[header], &n, (unsigned char*)&raw[header],
                       raw.size() - header) == MZ_OK);
    packed.resize(header + n);
    for (auto* data : {&raw, &packed})
    {
        WapWwd* w = WAP_WwdLoadFromData(data->data(), data->size());
        assert(w && w->planesCount == 1 && w->planes[0].tilesCount == count);
        for (unsigned i = 0; i < count; ++i) assert(w->planes[0].tiles[i] == (int)i);
        WAP_WwdDestroy(w);
    }
    packed.back() ^= 1;
    assert(!WAP_WwdLoadFromData(packed.data(), packed.size()));
    packed.back() ^= 1;
    assert(!WAP_WwdLoadFromData(packed.data(), packed.size() / 2));
    assert(!WAP_WwdLoadFromData(packed.data(), packed.size() - 1));
    assert(!WAP_WwdLoadFromData(raw.data(), 3));
    put(raw, header + 96, 0xffffffffu);
    put(raw, header + 100, 2);
    assert(!WAP_WwdLoadFromData(raw.data(), raw.size()));
}

int main()
{
    testGrid(false);
    testGrid(true);
}
