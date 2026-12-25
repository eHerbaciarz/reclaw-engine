/* The game's window on the TV only, or on the TV and the GamePad (menus: they
 * are worked with a finger there). devkitPro's SDL reads this flag at every
 * present, but has no call to change it after the window was made. */
#include "SDL_internal.h"
#include "video/SDL_sysvideo.h"

void ReclawWiiU_ShowOnGamepad(SDL_Window *window, int on)
{
    if (!window) return;
    if (on) window->flags &= ~(Uint32)SDL_WINDOW_WIIU_TV_ONLY;
    else window->flags |= SDL_WINDOW_WIIU_TV_ONLY;
}
