#pragma once

// Pictures of the on-screen controls (TouchPad) that the game has none for:
// the two arrows round the weapon in hand,
// the magnifying glasses of the view zoom, a cutlass (the sword button, should
// Claw's own picture be missing). Drawn by the program (nothing from CLAW.REZ),
// antialiased, with a dark outline so they show on any level.

#include <cstdint>
#include <vector>

namespace TouchIcons
{
    enum Icon { Sword, SwapArrows, ZoomOut, ZoomIn, IconCount };

    // size x size pixels, R G B A bytes; the icon fills the square.
    std::vector<uint8_t> Draw(Icon icon, int size);

    // The sword button: a close-up of Claw's thrust (the game's own frame, ARGB
    // pixels) - edges smoothed (xBR), turned so that the blade points up to the
    // right, outlined, cut to a circle that fills the square.
    std::vector<uint8_t> CloseUp(const uint32_t* argb, int w, int h, int size);

    // Weapon change: a weapon from its HUD picture, without the yellow plate that
    // the number is written on, smoothed and outlined the same way.
    std::vector<uint8_t> Weapon(const uint32_t* argb, int w, int h, int size);
}
