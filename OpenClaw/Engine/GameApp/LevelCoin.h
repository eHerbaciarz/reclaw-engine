#pragma once
#include <cstdint>
#include <string>
#include <vector>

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


// Only non-interactive scenery from custom levels without scripting.
// Repeated decorations share the logic and image-set strings.
struct LevelScenery
{
    struct Kind { std::string logic, image; };
    struct Item
    {
        int x, y, z, frame;
        unsigned flags, kind;
        std::uint32_t actor;
    };
    std::vector<Kind> kinds;
    std::vector<Item> items;
};
