#pragma once

// Pictures of the on-screen controls (TouchPad) that the game has none for:
// a cutlass for the sword button, the two arrows round the weapon in hand,
// the magnifying glasses of the view zoom. Drawn by the program (nothing from
// CLAW.REZ), antialiased, with a dark outline so they show on any level.

#include <cstdint>
#include <vector>

namespace TouchIcons
{
    enum Icon { Sword, SwapArrows, ZoomOut, ZoomIn, IconCount };

    // size x size pixels, R G B A bytes; the icon fills the square.
    std::vector<uint8_t> Draw(Icon icon, int size);
}
