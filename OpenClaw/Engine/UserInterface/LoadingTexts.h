#pragma once

// The texts of the level loading screen ("LEVEL 4", the level's name,
// "LOADING...") in the font of Options > Graphics > Font. They are painted
// into the game's pictures: Font: Classic shows those as they are; Shaded and
// ReClaw get the parchment without texts (ASSETS/GAME/SCREENS/, made by
// scripts/make_loading_plates.py) and the texts written on it.

#include <memory>

struct SDL_Renderer;
class Image;

namespace LoadingTexts
{
    // Before the loading screen of a level. False: the game's own picture
    // stays (Font: Classic, or something could not be made).
    bool Begin(int level);
    bool IsActive();
    // The whole parchment (648x486 for the 640x480 screen); small consoles
    // use it as the background.
    std::shared_ptr<Image> Plate();
    // Over the background. x0: left edge of the 640x480 screen in screen
    // pixels, scale: screen pixels per its pixel.
    void Render(SDL_Renderer* pRenderer, int x0, double scale);
    void End();
}
