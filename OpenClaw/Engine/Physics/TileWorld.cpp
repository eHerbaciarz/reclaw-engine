#include "TileWorld.h"
#include <algorithm>
#include <cfloat>
#include <new>

void TileWorld::Clear()
{
    for (Rect* c : m_Chunks) delete[] c;
    std::vector<Rect*>().swap(m_Chunks);
    m_Count = 0;
    std::vector<uint32_t>().swap(m_CellStart);
    std::vector<uint32_t>().swap(m_CellItems);
    m_Cols = m_Rows = 0;
    m_Dirty = false;
}

void TileWorld::Add(float x, float y, float w, float h, Type type, uint16_t category, uint32_t id)
{
    if (w <= 0 || h <= 0) return;
    if (m_Count == m_Chunks.size() * kChunk)
    {
        Rect* c = new (std::nothrow) Rect[kChunk];
        if (!c) return;
        m_Chunks.push_back(c);
    }
    At((uint32_t)m_Count++) = Rect{ x, y, x + w, y + h, category, (uint8_t)type, id };
    m_Dirty = true;
}

size_t TileWorld::MemoryBytes() const
{
    return m_Chunks.size() * kChunk * sizeof(Rect) + (m_CellStart.capacity() + m_CellItems.capacity()) * sizeof(uint32_t);
}

void TileWorld::Build()
{
    m_Dirty = false;
    float maxX = -FLT_MAX, maxY = -FLT_MAX;
    m_MinX = m_MinY = FLT_MAX;
    for (uint32_t i = 0; i < m_Count; ++i)
    {
        const Rect& r = At(i);
        m_MinX = std::min(m_MinX, r.l); m_MinY = std::min(m_MinY, r.t);
        maxX = std::max(maxX, r.r); maxY = std::max(maxY, r.b);
    }
    m_Cols = (int)((maxX - m_MinX) / kCell) + 1;
    m_Rows = (int)((maxY - m_MinY) / kCell) + 1;
    std::vector<uint32_t>().swap(m_CellStart);
    m_CellStart.assign((size_t)m_Cols * m_Rows + 1, 0);

    auto span = [&](const Rect& r, int& c0, int& c1, int& r0, int& r1) {
        c0 = (int)((r.l - m_MinX) / kCell); c1 = std::min(m_Cols - 1, (int)((r.r - m_MinX) / kCell));
        r0 = (int)((r.t - m_MinY) / kCell); r1 = std::min(m_Rows - 1, (int)((r.b - m_MinY) / kCell));
    };
    // count, prefix sums, fill (no small allocations per cell)
    size_t total = 0;
    for (uint32_t i = 0; i < m_Count; ++i)
    {
        const Rect& r = At(i);
        int c0, c1, r0, r1;
        span(r, c0, c1, r0, r1);
        for (int y = r0; y <= r1; ++y)
            for (int x = c0; x <= c1; ++x) { m_CellStart[y * m_Cols + x + 1]++; ++total; }
    }
    for (size_t i = 1; i < m_CellStart.size(); ++i) m_CellStart[i] += m_CellStart[i - 1];
    std::vector<uint32_t>().swap(m_CellItems);
    m_CellItems.resize(total);
    std::vector<uint32_t> fill(m_CellStart.begin(), m_CellStart.end() - 1);
    for (uint32_t i = 0; i < (uint32_t)m_Count; ++i)
    {
        int c0, c1, r0, r1;
        span(At(i), c0, c1, r0, r1);
        for (int y = r0; y <= r1; ++y)
            for (int x = c0; x <= c1; ++x) m_CellItems[fill[y * m_Cols + x]++] = i;
    }
}

bool TileWorld::RayCast(float x1, float y1, float x2, float y2, uint32_t mask, float& fraction)
{
    bool hit = false;
    float best = 1.0f;
    const float dx = x2 - x1, dy = y2 - y1;
    Query(std::min(x1, x2), std::min(y1, y2), std::max(x1, x2), std::max(y1, y2), [&](const Rect& r) {
        if (!(r.category & mask)) return;
        // slab test
        float t0 = 0.0f, t1 = best;
        const float o[2] = { x1, y1 }, d[2] = { dx, dy };
        const float lo[2] = { r.l, r.t }, hi[2] = { r.r, r.b };
        for (int a = 0; a < 2; ++a)
        {
            if (d[a] == 0.0f)
            {
                if (o[a] < lo[a] || o[a] > hi[a]) return;
                continue;
            }
            float ta = (lo[a] - o[a]) / d[a], tb = (hi[a] - o[a]) / d[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            if (t0 > t1) return;
        }
        // (Box2D does not report a ray that starts inside a box)
        if (t0 <= 0.0f && x1 >= r.l && x1 <= r.r && y1 >= r.t && y1 <= r.b) return;
        if (t0 < best || !hit) { best = t0; hit = true; }
    });
    if (hit) fraction = best;
    return hit;
}
