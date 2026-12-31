#pragma once
#include <cstdint>

// Only authored, stationary coins. Dropped loot has its own physics and lifetime.
struct LevelCoin
{
    int x, y, z;
    unsigned flags;
    std::uint32_t actor;

    bool InRange(int cx, int cy, int radiusX, int radiusY) const
    {
        const std::int64_t dx = std::int64_t(x) - cx, dy = std::int64_t(y) - cy;
        return dx >= -radiusX && dx <= radiusX && dy >= -radiusY && dy <= radiusY;
    }
};
