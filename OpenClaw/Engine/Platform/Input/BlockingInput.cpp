#include "BlockingInput.h"
#include "PadMouse.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../UserInterface/SecondScreen.h"

#ifndef __EMSCRIPTEN__

#include <SDL2/SDL.h>

#ifdef __SWITCH__
#include <switch.h>
#endif
#ifdef __3DS__
#include <3ds.h>
#endif
#ifdef __PSL1GHT__
#include "Ps3Pad.h"
#endif

namespace
{
    // Screens shown before the game opens its controllers (the "CLAW.REZ
    // not found" screen) would get no button events: open them here.
    void EnsureControllers()
    {
#ifdef __PSL1GHT__
        return;   // PS3: read directly (Ps3Pad)
#endif
        if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0)
        {
            if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) return;
        }
        for (int i = 0; i < SDL_NumJoysticks(); ++i)
        {
            if (!SDL_IsGameController(i)) continue;
            SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
            if (SDL_GameControllerFromInstanceID(id)) continue;   // already open
            SDL_GameControllerOpen(i);
        }
    }

    bool g_Tapped = false;
    float g_TapX = 0.0f, g_TapY = 0.0f;

    // The finger's place on the game's screen, 0..1. Where SDL makes no mouse
    // of the touches (Switch, 3DS, Wii U) the sword cursor goes there too.
    void FingerAt(const SDL_Event& e, float& x, float& y)
    {
        x = e.tfinger.x;
        y = e.tfinger.y;
        SecondScreen::TouchToGame(x, y);
#if defined(__SWITCH__) || defined(__3DS__) || defined(__WIIU__)
        int w = 0, h = 0;
        if (g_pApp && g_pApp->GetWindow()) SDL_GetWindowSize(g_pApp->GetWindow(), &w, &h);
        if (w > 0 && h > 0) PadMouse::SetPosition((int)(x * w), (int)(y * h));
#endif
    }

#ifdef __SWITCH__
    PadState g_Pad;
    bool g_PadReady = false;

    void EnsurePad()
    {
        if (!g_PadReady)
        {
            padConfigureInput(8, HidNpadStyleSet_NpadStandard);   // 8: keep player 2 (race) connected
            padInitializeDefault(&g_Pad);
            g_PadReady = true;
            padUpdate(&g_Pad);
        }
    }
#endif

#ifdef __PSL1GHT__
    unsigned g_Ps3Prev[MAX_PORT_NUM] = {};

    unsigned Ps3Buttons(const padData& d)
    {
        return (d.BTN_CROSS ? 1u : 0u) | (d.BTN_CIRCLE ? 2u : 0u) | (d.BTN_START ? 4u : 0u) |
               (d.BTN_UP ? 8u : 0u) | (d.BTN_DOWN ? 16u : 0u) | (d.BTN_SELECT ? 32u : 0u) |
               (d.BTN_R3 ? 64u : 0u);
    }
#endif
}

namespace BlockingInput
{
    int Poll()
    {
        int result = None;
        g_Tapped = false;
#ifdef __SWITCH__
        EnsurePad();
        padUpdate(&g_Pad);
        u64 down = padGetButtonsDown(&g_Pad);
        // Only the stick here: the buttons come from SDL below, mapped the
        // same way as in the game's own menus (so the same button confirms
        // everywhere, whatever SDL reports for the Nintendo labels).
        if (down & HidNpadButton_StickLUp) result |= Up;
        if (down & HidNpadButton_StickLDown) result |= Down;
#endif
#ifdef __PSL1GHT__
        // PS3: the pads read directly too (the "CLAW.REZ not found" screen
        // could not be left with SDL's controller events alone).
        {
            for (int i = 0; i < MAX_PORT_NUM; ++i)
            {
                padData d;
                if (!Ps3Pad::State(i, d)) continue;
                const unsigned now = Ps3Buttons(d);
                unsigned pressed = now & ~g_Ps3Prev[i];
                g_Ps3Prev[i] = now;
                if (pressed & (1u | 64u)) result |= Accept;   // (R3 = mouse button)
                if (pressed & (2u | 32u)) result |= Back;
                if (pressed & 4u) result |= Start;
                if (pressed & 8u) result |= Up;
                if (pressed & 16u) result |= Down;
            }
        }
#endif
        EnsureControllers();
        SDL_PumpEvents();
        SDL_Event ev[16];
        int n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_KEYDOWN, SDL_KEYDOWN);
        for (int i = 0; i < n; ++i)
        {
            switch (ev[i].key.keysym.sym)
            {
                case SDLK_UP: result |= Up; break;
                case SDLK_DOWN: result |= Down; break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: result |= Accept; break;
                case SDLK_ESCAPE: case SDLK_BACKSPACE: result |= Back; break;
                default: break;
            }
        }
        n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERBUTTONDOWN);
        for (int i = 0; i < n; ++i)
        {
            switch (ev[i].cbutton.button)
            {
                case SDL_CONTROLLER_BUTTON_DPAD_UP: result |= Up; break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN: result |= Down; break;
                case SDL_CONTROLLER_BUTTON_A: result |= Accept; break;
                case SDL_CONTROLLER_BUTTON_RIGHTSTICK: result |= Accept; break;   // = mouse button
                case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: result |= Back; break;
                case SDL_CONTROLLER_BUTTON_START: result |= Start; break;
                default: break;
            }
        }
        // a real mouse or finger takes the cursor over from the right stick
        n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_MOUSEMOTION, SDL_MOUSEMOTION);
        for (int i = 0; i < n; ++i) PadMouse::OnSdlEvent(ev[i]);
        n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONDOWN);
        if (n > 0)
        {
            result |= Accept;
            int w = 0, h = 0;
            if (SDL_Window* window = SDL_GetWindowFromID(ev[n - 1].button.windowID)) SDL_GetWindowSize(window, &w, &h);
            if (w > 0 && h > 0)
            {
                g_Tapped = true;
                g_TapX = ev[n - 1].button.x / (float)w;
                g_TapY = ev[n - 1].button.y / (float)h;
            }
        }
        n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_FINGERDOWN, SDL_FINGERDOWN);
        if (n > 0)
        {
            result |= Accept;
            g_Tapped = true;
            FingerAt(ev[n - 1], g_TapX, g_TapY);
        }
        n = SDL_PeepEvents(ev, 16, SDL_GETEVENT, SDL_FINGERMOTION, SDL_FINGERMOTION);
        if (n > 0)
        {
            float x, y;
            FingerAt(ev[n - 1], x, y);
        }
        if (SDL_PeepEvents(ev, 16, SDL_PEEKEVENT, SDL_QUIT, SDL_QUIT) > 0) result |= Quit;
        if (!AppAlive()) result |= Quit;
        return result;
    }

    bool TakeTap(float& x, float& y)
    {
        if (!g_Tapped) return false;
        g_Tapped = false;
        x = g_TapX;
        y = g_TapY;
        return true;
    }

    void Reset()
    {
#ifdef __SWITCH__
        EnsurePad();
        padUpdate(&g_Pad);   // buttons held now do not count as new presses
#endif
#ifdef __PSL1GHT__
        // the same on the PS3: Cross still down from the score screen
        // skipped the movie after it at once
        for (int i = 0; i < MAX_PORT_NUM; ++i)
        {
            padData d;
            g_Ps3Prev[i] = Ps3Pad::State(i, d) ? Ps3Buttons(d) : 0u;
        }
#endif
        Flush();
    }

    void Flush()
    {
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_KEYDOWN, SDL_TEXTINPUT);
        SDL_FlushEvents(SDL_MOUSEMOTION, SDL_MOUSEWHEEL);
        SDL_FlushEvents(SDL_JOYAXISMOTION, SDL_JOYBUTTONUP);
        SDL_FlushEvents(SDL_CONTROLLERAXISMOTION, SDL_CONTROLLERBUTTONUP);
        SDL_FlushEvents(SDL_FINGERDOWN, SDL_FINGERMOTION);
    }

    bool AppAlive()
    {
#if defined(__SWITCH__)
        return appletMainLoop();
#elif defined(__3DS__)
        return aptMainLoop();
#else
        return true;
#endif
    }
}

#else

namespace BlockingInput
{
    int Poll() { return None; }
    bool TakeTap(float&, float&) { return false; }
    void Reset() { }
    void Flush() { }
    bool AppAlive() { return true; }
}

#endif
