#pragma once
// ReClaw: what each console port turns on, in one place (instead of the same
// list of platforms repeated through the engine). Included by SharedDefines.h.

// Actors that only animate or wait to be touched (scenery, pickups) are not
// updated, and their physics bodies switched off, when far from the screen.
#if defined(__vita__) || defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_PAUSE_FAR_SCENERY 1
#endif

// Ordinary enemies far from the screen wait too (bodies switched off); the
// "far" margin is half a screen instead of a whole one (the CPU is the limit).
#if defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_PAUSE_FAR_ENEMIES 1
#endif

// More of it on the two slowest: kegs and crumbling pegs wait too, waiting
// actors are looked at every 4th step, their bodies left out of the lists.
#if defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST)
#define RECLAW_PAUSE_FAR_MORE 1
#endif

// Own WAV decoder (SDL's resampler took 15-225 ms a sound on these CPUs),
// decoded sizes estimated from the header, slow file loads logged. PS2 too:
// SDL_mixer kept a buffer 4x the WAV for every 8-bit sound (twice the PCM).
#if defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_FAST_WAV 1
#endif

// Box2D with its recommended solver iterations (8 / 3 instead of 10 / 8).
#if defined(__vita__) || defined(__3DS__) || defined(__PSL1GHT__) || defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_PSP) || defined(RECLAW_WII)
#define RECLAW_LIGHT_PHYSICS 1
#endif

// Smoothing and view zoom through SDL's own (GPU) renderer; the 3DS and PS3
// do them in their GPU layers (RECLAW_GPU). Not on PS2, Dreamcast and Wii:
// the level is 1:1 there (448 / 480 rows) and more of it would cost speed.
#if defined(__SWITCH__) || defined(__vita__) || defined(__WIIU__) || defined(__PS4__)
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#endif
// Steam Deck, PortMaster handhelds, PlayStation Classic: the same as on the
// consoles (always full screen: no fullscreen switch, no resolutions).
#if defined(OPENCLAW_STEAMDECK) || defined(OPENCLAW_PORTMASTER)
#define RECLAW_LINUX_HANDHELD 1
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#endif
// PSP: the view zoom only (the screen shows 272 of the level's 480 rows, at
// 70 % 388). At the normal view the level is 1:1, so there is nothing to
// smooth; zoomed out the pictures are sampled smoothly by themselves (plain
// sampling would drop whole rows of pixels).
#if defined(RECLAW_PSP)
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_SMOOTH_WHEN_ZOOMED 1
#endif
// PS2, Dreamcast, Wii: a 4:3 picture already, no 4:3 / widescreen choice.
#if defined(RECLAW_PS2) || defined(RECLAW_DREAMCAST) || defined(RECLAW_WII)
#define RECLAW_ONLY_43 1
#endif
// PC (Windows, Linux, macOS): smoothing (off by default - sharp pixels as in
// the original) and the view zoom, also on the + / - keys like the original's
// play area.
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__) && \
    (defined(_WIN32) || defined(__linux__) || defined(__APPLE__)) && !defined(RECLAW_SDL_SMOOTH)
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_SMOOTH_DEFAULT_OFF 1
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_VIEW_ZOOM_KEYS 1
// Options > Graphics > fullscreen on / off (the browser has its own)
#define RECLAW_DESKTOP_FULLSCREEN 1
#endif
// Android: the on-screen controls (TouchPad), and the view zoom as on PC: in
// Options > Graphics, on + / - of a keyboard and on two on-screen buttons. On
// a phone's small screen also closer than the original's view (120, 140 %).
// Smoothing as on the Switch. (RECLAW_TOUCH_TEST: the same on a PC, for trying.)
#if defined(__ANDROID__) || defined(RECLAW_TOUCH_TEST)
#define RECLAW_TOUCH_UI 1
#define RECLAW_VIEW_ZOOM_CLOSER 1
#ifndef RECLAW_SDL_VIEW_ZOOM
#define RECLAW_SDL_SMOOTH 1
#define RECLAW_SDL_VIEW_ZOOM 1
#define RECLAW_VIEW_ZOOM_KEYS 1
#endif
#endif
// Options > Graphics > Filter (Scale2x, 2xSaI, xBR): the pictures twice as big each
// way, 4x the memory. Not on 3DS, PS3, PS2, Dreamcast, PSP and Wii (filters_test=1 in
// port_settings.txt shows it there too, for trying) nor in the browser.
#if defined(RECLAW_SDL_SMOOTH)
#define RECLAW_PIXEL_FILTERS 1
#endif
