#ifndef __TILEWORLD_H__
#define __TILEWORLD_H__
// The level's collision tiles without Box2D (config.xml <PhysicsEngine>tiles):
// plain rectangles in pixels, found through a grid. ClawPhysics keeps the
// moving bodies in Box2D but moves them against these rectangles itself after
// each step (ClawPhysics::ResolveTiles), like the 1997 game moved everything
// against its tile attributes.
#include <cstddef>
#include <cstdint>
#include <vector>

class TileWorld
{
public:
    enum Type : uint8_t { Solid = 1, Ground = 2, Death = 3 };   // Ground = one-way (from above)

    struct Rect
    {
        float l, t, r, b;
        uint16_t category;   // CollisionFlag_Solid / _Ground / _Death
        uint8_t type;
        uint32_t id;         // (sensors: index of the sensor)
    };

    void Clear();
    void Add(float x, float y, float w, float h, Type type, uint16_t category, uint32_t id = 0);
    size_t Count() const { return m_Count; }
    size_t MemoryBytes() const;
    void Prepare() { if (m_Dirty && m_Count) Build(); }   // (the grid, else on the first query)

    // Calls f(const Rect&) once for every rectangle overlapping the box.
    template<class F> void Query(float l, float t, float r, float b, F f);

    // Nearest hit on the segment (fraction 0..1) with a rectangle whose
    // category is in mask; false if none.
    bool RayCast(float x1, float y1, float x2, float y2, uint32_t mask, float& fraction);

private:
    void Build();

    // in blocks of 1024 (20 KB): one big array growing while the level
    // loads would need ever larger free blocks (PS2: ~20000 tiles)
    static constexpr uint32_t kChunk = 1024;
    std::vector<Rect*> m_Chunks;
    size_t m_Count = 0;
    Rect& At(uint32_t i) { return m_Chunks[i / kChunk][i % kChunk]; }
public:
    ~TileWorld() { Clear(); }
private:
    std::vector<uint32_t> m_CellStart;   // (cols * rows + 1) offsets into m_CellItems
    std::vector<uint32_t> m_CellItems;
    float m_MinX = 0, m_MinY = 0;
    int m_Cols = 0, m_Rows = 0;
    bool m_Dirty = false;
    static constexpr float kCell = 256.0f;
};

template<class F> void TileWorld::Query(float l, float t, float r, float b, F f)
{
    if (!m_Count) return;
    if (m_Dirty) Build();
    int c0 = (int)((l - m_MinX) / kCell), c1 = (int)((r - m_MinX) / kCell);
    int r0 = (int)((t - m_MinY) / kCell), r1 = (int)((b - m_MinY) / kCell);
    if (c1 < 0 || r1 < 0 || c0 >= m_Cols || r0 >= m_Rows) return;
    if (c0 < 0) c0 = 0;
    if (r0 < 0) r0 = 0;
    if (c1 >= m_Cols) c1 = m_Cols - 1;
    if (r1 >= m_Rows) r1 = m_Rows - 1;
    for (int cy = r0; cy <= r1; ++cy)
        for (int cx = c0; cx <= c1; ++cx)
        {
            const int cell = cy * m_Cols + cx;
            for (uint32_t i = m_CellStart[cell]; i < m_CellStart[cell + 1]; ++i)
            {
                const Rect& rc = At(m_CellItems[i]);
                if (rc.r < l || rc.l > r || rc.b < t || rc.t > b) continue;
                // a rectangle over several cells: only from the first cell
                // that both it and the box cover
                int fx = (int)((rc.l - m_MinX) / kCell), fy = (int)((rc.t - m_MinY) / kCell);
                if (fx < c0) fx = c0;
                if (fy < r0) fy = r0;
                if (fx != cx || fy != cy) continue;
                f(rc);
            }
        }
}

#endif
