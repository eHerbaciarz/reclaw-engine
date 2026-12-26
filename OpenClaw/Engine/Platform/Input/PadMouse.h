#pragma once

#include <SDL2/SDL.h>

struct AppEvent;

// The right analog stick is a mouse: it moves the sword cursor, pressing the
// stick (R3) is the left mouse button. Works on every platform whose pad has a
// right stick (New 3DS: the C-stick, which cannot be pressed).
//
// The cursor has a position of its own instead of warping the system's: several
// consoles have no system cursor. It counts from the moment the stick moves
// until a real mouse or the touch screen is used.
namespace PadMouse
{
    // Once per frame in the game loop: moves the cursor and tells the menus.
    void Update();

    // Screens with their own loop (lists, custom levels): only moves the cursor.
    void UpdatePosition();

    // Right stick / R3 from the engine's pad events (the browser, autoplay).
    // Returns true when the event was the mouse's.
    bool OnAppEvent(const AppEvent& evt);

    // Every event from SDL's queue: a real mouse or finger takes the cursor over.
    void OnSdlEvent(const SDL_Event& evt);

    // A finger on a screen SDL makes no mouse of (Switch, 3DS, Wii U): the
    // cursor goes there (window coordinates) and stays.
    void SetPosition(int x, int y);

    // Like SDL_GetMouseState (window coordinates), with the stick's cursor.
    void GetState(int* x, int* y);

    // True while the stick is what moves the cursor.
    bool Active();
}
