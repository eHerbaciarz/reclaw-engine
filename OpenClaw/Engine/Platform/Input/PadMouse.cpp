#include "PadMouse.h"

#include "../../GameApp/BaseGameApp.h"
#include "../Events/AppEvent.h"

#include <algorithm>
#include <cmath>

#ifdef __PSL1GHT__
#include "Ps3Pad.h"
#endif

namespace
{
    const float kDeadzone = 0.20f;
    const float kWindowHeightsPerSecond = 1.1f;   // at full tilt

    bool g_Active = false;        // the stick moved the cursor last
    bool g_EverMoved = false;
    bool g_ButtonDown = false;    // R3 is held as the left mouse button
    float g_X = 0.0f, g_Y = 0.0f; // window coordinates
    float g_EventX = 0.0f, g_EventY = 0.0f;   // stick reported through AppEvents
    Uint32 g_LastTicks = 0;

    // The most tilted right stick of all pads. Read directly, not from events:
    // the screens with their own loop drop queued events, and a lost "back in
    // the middle" would leave the cursor drifting.
    void ReadStick(float& x, float& y)
    {
        x = g_EventX;
        y = g_EventY;
        auto consider = [&](float px, float py) {
            if (px * px + py * py > x * x + y * y) { x = px; y = py; }
        };
#if defined(__EMSCRIPTEN__)
        (void)consider;   // (the browser's pads only come as events)
#elif defined(__PSL1GHT__)
        for (int port = 0; port < 2; ++port)
        {
            padData d;
            if (Ps3Pad::State(port, d))
                consider(((int)d.ANA_R_H - 128) / 127.0f, ((int)d.ANA_R_V - 128) / 127.0f);
        }
#else
        if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0) return;
        for (int i = 0; i < SDL_NumJoysticks(); ++i)
        {
            SDL_GameController* pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
            if (!pad) continue;
            consider(SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f,
                     SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f);
        }
#endif
    }

    bool WindowSize(int& w, int& h)
    {
        w = h = 0;
        if (!g_pApp) return false;
#ifdef __EMSCRIPTEN__
        w = (int)g_pApp->GetWindowSize().x;
        h = (int)g_pApp->GetWindowSize().y;
#else
        if (g_pApp->GetWindow()) SDL_GetWindowSize(g_pApp->GetWindow(), &w, &h);
#endif
        return w > 0 && h > 0;
    }

    void RealMouse(int* x, int* y)
    {
#ifdef __EMSCRIPTEN__
        *x = g_pApp ? g_pApp->GetPointerX() : 0;
        *y = g_pApp ? g_pApp->GetPointerY() : 0;
#else
        SDL_GetMouseState(x, y);
#endif
    }

    // Returns true when the cursor went to another pixel.
    bool Move()
    {
        const Uint32 now = SDL_GetTicks();
        // (after a loading or a pause in calls: one ordinary frame)
        const Uint32 passed = now - g_LastTicks;
        const float dt = passed > 100 ? 0.016f : passed / 1000.0f;
        g_LastTicks = now;

        float x, y;
        ReadStick(x, y);
        const float tilt = std::sqrt(x * x + y * y);
        int w, h;
        if (tilt < kDeadzone || !WindowSize(w, h)) return false;

        if (!g_Active)
        {
            int mx = 0, my = 0;
            RealMouse(&mx, &my);
            // never moved yet (consoles): from the middle of the screen
            if (!g_EverMoved && mx <= 0 && my <= 0) { mx = w / 2; my = h / 2; }
            if ((int)g_X != mx || (int)g_Y != my) { g_X = (float)mx; g_Y = (float)my; }
            g_Active = g_EverMoved = true;
        }

        const int oldX = (int)g_X, oldY = (int)g_Y;
        // squared: slow and exact near the middle, fast at the edge
        const float amount = std::min(1.0f, (tilt - kDeadzone) / (1.0f - kDeadzone));
        const float step = amount * amount * kWindowHeightsPerSecond * h * dt;
        g_X = std::max(0.0f, std::min((float)(w - 1), g_X + x / tilt * step));
        g_Y = std::max(0.0f, std::min((float)(h - 1), g_Y + y / tilt * step));
#ifdef __EMSCRIPTEN__
        // the browser's pointer position is the engine's own: kept there, and
        // picked up from there again (a real mouse may have moved it)
        g_pApp->SetPointerPosition((int)g_X, (int)g_Y);
        g_Active = false;
#endif
        g_pApp->SetLastInputSource(BaseGameApp::LastInput_Mouse);
        return (int)g_X != oldX || (int)g_Y != oldY;
    }

    void SendButton(bool down)
    {
        int x = 0, y = 0;
        PadMouse::GetState(&x, &y);
        SDL_Event e;
        SDL_zero(e);
        e.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.state = down ? SDL_PRESSED : SDL_RELEASED;
        e.button.clicks = 1;
        e.button.x = x;
        e.button.y = y;
        g_pApp->OnEvent(e);
    }
}

namespace PadMouse
{
    void Update()
    {
        if (!Move()) return;
        SDL_Event e;
        SDL_zero(e);
        e.type = SDL_MOUSEMOTION;
        e.motion.state = g_ButtonDown ? SDL_BUTTON_LMASK : 0;
        e.motion.x = (int)g_X;
        e.motion.y = (int)g_Y;
        g_pApp->OnEvent(e);
    }

    void UpdatePosition() { Move(); }

    bool OnAppEvent(const AppEvent& evt)
    {
        if (!g_pApp) return false;
        if (evt.type == AppEventType::GamepadAxis)
        {
            if (evt.gamepadAxis.axis == GamepadAxis::RightStickX) { g_EventX = evt.gamepadAxis.value; return true; }
            if (evt.gamepadAxis.axis == GamepadAxis::RightStickY) { g_EventY = evt.gamepadAxis.value; return true; }
            return false;
        }
        const bool down = evt.type == AppEventType::GamepadButtonDown;
        if ((!down && evt.type != AppEventType::GamepadButtonUp) ||
            evt.gamepadButton.button != GamepadButton::RightStick)
        {
            return false;
        }
        // While playing the mouse belongs to player 1.
        if (down && evt.gamepadButton.gamepadIndex == 1 && !g_pApp->IsMenuActive()) return true;
        if (!down && !g_ButtonDown) return true;
        g_ButtonDown = down;
        g_pApp->SetLastInputSource(BaseGameApp::LastInput_Mouse);
        SendButton(down);
        return true;
    }

    void OnSdlEvent(const SDL_Event& evt)
    {
        if (evt.type == SDL_MOUSEMOTION || evt.type == SDL_MOUSEBUTTONDOWN || evt.type == SDL_FINGERDOWN)
            g_Active = false;
    }

    void SetPosition(int x, int y)
    {
        g_X = (float)x;
        g_Y = (float)y;
        g_Active = g_EverMoved = true;
    }

    void GetState(int* x, int* y)
    {
        int mx = 0, my = 0;
        if (g_Active) { mx = (int)g_X; my = (int)g_Y; }
        else RealMouse(&mx, &my);
        if (x) *x = mx;
        if (y) *y = my;
    }

    bool Active() { return g_Active; }
}
