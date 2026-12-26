#pragma once

// The second screen of the 3DS (bottom screen, 320x240) and the Wii U
// (GamePad, 854x480): the main menu's map picture as the background, and on
// top of it the player's status - level, treasure score, health, lives,
// ammunition with the selected weapon, power-up time and, in a race, the
// race clock. The game itself runs on the top screen / the TV.
//
// Drawn with its own window and renderer; redrawn only when something on it
// changes (the 3DS renders in software).

#include <SDL2/SDL.h>

namespace SecondScreen
{
    // Creates the window when the platform has a second screen.
    void Init();
    void Shutdown();
    bool IsActive();
    // The fonts opened again (Options > Language: the text font of the new
    // language, e.g. Cyrillic for Russian).
    void ReloadFonts();
    // 3DS: the level's HUD (treasure, health, lives, weapons) is shown here
    // instead of on the top screen (less to draw there, 3D included).
    bool ShowsHud();

    // Once per frame, after the main screen has been drawn.
    void Update();

    // Just the map picture (while a level loads).
    void ShowBackgroundOnly();

    // Screens with their own loop (lists, custom levels, the movie menu), after
    // each frame shown: 3DS - the bottom screen shows them too. MirrorEnd: such
    // a screen closed outside the menus (the map picture again).
    void MirrorNow();
    void MirrorEnd();

    // A touch (0..1 of the touch screen) as a place on the game's screen (0..1):
    // the 3DS's bottom screen shows the middle of the top one. Elsewhere the same.
    void TouchToGame(float& x, float& y);

    // 3DS, Wii U: in the menus the touch screen shows the menu too, and touching
    // it works like the mouse on the menu (moves the sword cursor, picks the
    // item); on the score screen a touch anywhere is a click. Takes the touch screen's finger events; true = used.
    bool HandleTouch(const SDL_Event& evt);
}
