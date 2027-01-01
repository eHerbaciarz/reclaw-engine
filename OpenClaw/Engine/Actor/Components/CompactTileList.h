#pragma once
#include <vector>
#include <cstdint>
#include <algorithm>
#include <cstddef>

// Uniform runs (empty cells and solid backgrounds) occupy a single entry.
// Dense blocks retain direct indexing, including a partial final block.
template<class ImageType>
class CompactTileList
{
public:
    void push_back(ImageType* image)
    {
        if (m_Last >= m_Images.size() || m_Images[m_Last] != image)
        {
            m_Last = 0;
            while (m_Last < m_Images.size() && m_Images[m_Last] != image) ++m_Last;
            if (m_Last == m_Images.size()) m_Images.push_back(image);
        }
        m_Tiles.push_back((uint16_t)m_Last);
    }

    ImageType* operator[](size_t i) const
    {
        if (m_Blocks.empty()) return m_Images[m_Tiles[i]];
        const uint32_t entry = m_Blocks[i / Block];
        return m_Images[(entry & Uniform) ? (entry & ~Uniform) : m_Tiles[entry + i % Block]];
    }

    void reserve(size_t n) { m_Tiles.reserve(n); }
    void shrink_to_fit()
    {
        if (m_Tiles.size() >= 8192 && m_Blocks.empty())
        {
            // Compact in place. The write position never overtakes unread tiles.
            size_t write = 0;
            m_Blocks.reserve((m_Tiles.size() + Block - 1) / Block);
            for (size_t i = 0; i < m_Tiles.size(); i += Block)
            {
                const size_t end = std::min(i + Block, m_Tiles.size());
                size_t j = i + 1;
                while (j < end && m_Tiles[i] == m_Tiles[j]) ++j;
                if (j == end) m_Blocks.push_back(Uniform | m_Tiles[i]);
                else
                {
                    m_Blocks.push_back((uint32_t)write);
                    for (size_t k = i; k < end; ++k) m_Tiles[write++] = m_Tiles[k];
                }
            }
            m_Tiles.resize(write);
        }
        m_Tiles.shrink_to_fit();
        m_Images.shrink_to_fit();
    }
    bool empty() const { return m_Tiles.empty() && m_Blocks.empty(); }
    size_t Bytes() const { return m_Tiles.capacity() * sizeof(uint16_t) + m_Blocks.capacity() * sizeof(uint32_t); }

private:
    static constexpr size_t Block = 32;
    static constexpr uint32_t Uniform = 0x80000000u;
    std::vector<uint32_t> m_Blocks;
    std::vector<uint16_t> m_Tiles;
    std::vector<ImageType*> m_Images;
    size_t m_Last = 0;
};
