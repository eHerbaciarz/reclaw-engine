#include "InputRecorder.h"
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"
#include "../Platform/Events/AppEvent.h"
#include "../Platform/Platform.h"
#include "../Actor/Actor.h"
#include "../Actor/Components/PositionComponent.h"
#include "../UserInterface/HumanView.h"
#include <cstdio>

extern double g_LogicMsCarry;   // BaseGameApp.cpp
#include <cstring>
#include <string>
#include <strings.h>
#include <vector>

namespace
{
    const char* const kButtons[] = { "A", "B", "X", "Y", "LeftBumper", "RightBumper", "LeftTrigger", "RightTrigger",
                                     "Back", "Start", "LeftStick", "RightStick", "DPadUp", "DPadDown", "DPadLeft",
                                     "DPadRight", "Guide" };
    const char* const kAxes[] = { "LeftStickX", "LeftStickY", "RightStickX", "RightStickY" };

    int s_On = -1;               // -1 not read yet
    bool s_Recording = false;
    bool s_Armed = false;        // level loaded, not playable yet (opening roll)
    std::vector<std::string> s_Early;   // keys pressed meanwhile: "@0" in the file
    uint32_t s_Tick = 0;         // logic steps since the program started
    uint32_t s_Origin = 0;       // step the level became playable
    uint32_t s_LastPos = 0;
    int s_FileNo = 0;
    std::string s_Path;
    std::string s_Pending;       // lines not yet in the file
    uint32_t s_LastFlush = 0;
    float s_Axis[4] = { 0, 0, 0, 0 };

    void Line(const std::string& l)
    {
        LOG_WARNING("[rec] " + l);
        s_Pending += l;
        s_Pending += '\n';
    }

    uint32_t Next() { return s_Tick + 1 - s_Origin; }   // the step an event arriving now is used in
    std::string Stamp() { return s_Recording ? "@" + std::to_string(Next()) : std::string("@0"); }

    void Event(const std::string& what)
    {
        if (s_Recording) Line(Stamp() + " " + what);
        else if (s_Armed) s_Early.push_back("@0 " + what);   // (written when step 0 comes)
    }

    bool LevelLoaded()
    {
        if (!g_pApp || !g_pApp->GetGameLogic()) return false;
        BaseGameLogic* pLogic = g_pApp->GetGameLogic();
        const GameState st = pLogic->GetGameState();
        return (st == GameState_IngameRunning || st == GameState_IngamePaused) && pLogic->GetClawActor();
    }

    void Start(const Point& claw)
    {
        BaseGameLogic* pLogic = g_pApp->GetGameLogic();
        shared_ptr<LevelData> pLevel = pLogic->GetCurrentLevelData();
        const int level = pLevel ? (int)pLevel->GetLevelNumber() : 0;
        const int checkpoint = pLevel ? (int)pLevel->GetLoadedCheckpointNumber() : 0;
        s_Recording = true;
        s_Origin = s_Tick;
        s_LastPos = 0;
        char name[64];
        snprintf(name, sizeof(name), "rec_L%d_%d.txt", level, ++s_FileNo);
        s_Path = Platform::DataDir() + name;
        s_Pending.clear();
        Line("# ReClaw input recording - replay: RECLAW_AUTOPLAY=<this file> ./openclaw");
        char l[128];
        snprintf(l, sizeof(l), "# physics %s, original movement %d", g_pApp->GetGlobalOptions()->physicsEngine.c_str(),
                 (int)g_pApp->GetGlobalOptions()->originalMovement);
        Line(l);
        snprintf(l, sizeof(l), "level %d %d", level, checkpoint);
        Line(l);
        Line("waitplay");
        snprintf(l, sizeof(l), "@0 phase %.6f", g_LogicMsCarry);
        Line(l);
        snprintf(l, sizeof(l), "@0 pos %.2f %.2f", claw.x, claw.y);
        Line(l);
        for (const std::string& e : s_Early) Line(e);
        s_Early.clear();
#if !defined(RECLAW_PS2)
        // (a new file; PS2: the log only)
        if (FILE* f = fopen(s_Path.c_str(), "w")) fclose(f);
#endif
    }

    void Stop()
    {
        if (!s_Recording) return;
        char l[64];
        snprintf(l, sizeof(l), "@%u end", s_Tick - s_Origin);
        Line(l);
        Line("quit");
        s_Recording = false;
        InputRecorder::Flush();
        LOG("[rec] saved " + s_Path);
    }
}

bool InputRecorder::Enabled()
{
    if (s_On < 0)
    {
        s_On = (g_pApp && g_pApp->GetGlobalOptions()->recordInput) ? 1 : 0;
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
        if (const char* env = getenv("RECLAW_RECORD")) s_On = (*env && *env != '0') ? 1 : 0;
#endif
        if (s_On) LOG("Input recording on (RecordInput): save/rec_*.txt, [rec] lines in the log");
    }
    return s_On > 0;
}

bool InputRecorder::LevelPlayable(double* pX, double* pY)
{
    if (!g_pApp || !g_pApp->GetGameLogic()) return false;
    BaseGameLogic* pLogic = g_pApp->GetGameLogic();
    if (pLogic->GetGameState() != GameState_IngameRunning || !pLogic->IsRunning()) return false;
    if (HumanView* pView = g_pApp->GetHumanView())
        if (pView->IsLevelRevealPending()) return false;
    StrongActorPtr claw = pLogic->GetClawActor();
    if (!claw || !claw->GetPositionComponent()) return false;
    const Point p = claw->GetPositionComponent()->GetPosition();
    if (pX) *pX = p.x;
    if (pY) *pY = p.y;
    return true;
}

void InputRecorder::Tick()
{
    if (!Enabled()) return;
    ++s_Tick;
    const bool loaded = LevelLoaded();
    if (!s_Recording && !s_Armed && loaded) { s_Armed = true; s_Early.clear(); }
    if (!loaded)
    {
        // the score screen, the menu or a new load
        if (s_Recording) Stop();
        s_Armed = false;
        s_Early.clear();
        return;
    }
    double x = 0, y = 0;
    if (s_Armed && LevelPlayable(&x, &y))
    {
        s_Armed = false;
        Start(Point(x, y));
    }
    if (s_Recording && s_Tick - s_Origin >= s_LastPos + 60)
    {
        if (StrongActorPtr claw = g_pApp->GetGameLogic()->GetClawActor())
        {
            // where Claw is every second: the replay compares
            const Point p = claw->GetPositionComponent()->GetPosition();
            s_LastPos = s_Tick - s_Origin;
            char l[64];
            snprintf(l, sizeof(l), "@%u pos %.2f %.2f", s_LastPos, p.x, p.y);
            Line(l);
        }
    }
    if (s_Recording && s_Tick - s_LastFlush >= 600) Flush();
}

void InputRecorder::OnSdlEvent(const SDL_Event& e)
{
    if (s_Recording && e.type == SDL_QUIT) { Stop(); return; }
    if ((!s_Recording && !s_Armed) || (e.type != SDL_KEYDOWN && e.type != SDL_KEYUP) || e.key.repeat) return;
    Event(std::string(e.type == SDL_KEYDOWN ? "down " : "up ") + SDL_GetKeyName(e.key.keysym.sym));
}

void InputRecorder::OnKeyThisStep(SDL_Keycode key, bool down)
{
    if (!s_Recording && !s_Armed) return;
    const std::string what = std::string(down ? "down " : "up ") + SDL_GetKeyName(key);
    if (s_Recording) Line("@" + std::to_string(s_Tick - s_Origin) + " " + what);
    else s_Early.push_back("@0 " + what);
}

void InputRecorder::OnAppEvent(const AppEvent& e)
{
    if (!s_Recording && !s_Armed) return;
    char l[96];
    if (e.type == AppEventType::GamepadButtonDown || e.type == AppEventType::GamepadButtonUp)
    {
        const bool down = e.type == AppEventType::GamepadButtonDown;
        if (down && e.gamepadButton.value > 0.0f && e.gamepadButton.value < 0.999f)
            snprintf(l, sizeof(l), "pad down %s %.3f", PadButtonName((int)e.gamepadButton.button), e.gamepadButton.value);
        else
            snprintf(l, sizeof(l), "pad %s %s", down ? "down" : "up", PadButtonName((int)e.gamepadButton.button));
        Event(l);
    }
    else if (e.type == AppEventType::GamepadAxis)
    {
        const int a = (int)e.gamepadAxis.axis;
        if (a >= 0 && a < 4)
        {
            if (s_Axis[a] == e.gamepadAxis.value) return;
            s_Axis[a] = e.gamepadAxis.value;
        }
        snprintf(l, sizeof(l), "pad axis %s %.3f", PadAxisName(a), e.gamepadAxis.value);
        Event(l);
    }
}

void InputRecorder::Flush()
{
    s_LastFlush = s_Tick;
    if (s_Pending.empty()) return;
#if !defined(RECLAW_PS2)
    if (FILE* f = fopen(s_Path.c_str(), "a"))
    {
        fwrite(s_Pending.data(), 1, s_Pending.size(), f);
        fclose(f);
    }
#endif
    s_Pending.clear();
}

const char* InputRecorder::PadButtonName(int button)
{
    return (button >= 0 && button < (int)(sizeof(kButtons) / sizeof(kButtons[0]))) ? kButtons[button] : "?";
}

int InputRecorder::PadButtonFromName(const char* name)
{
    for (int i = 0; i < (int)(sizeof(kButtons) / sizeof(kButtons[0])); ++i)
        if (!strcasecmp(kButtons[i], name)) return i;
    return -1;
}

const char* InputRecorder::PadAxisName(int axis)
{
    return (axis >= 0 && axis < 4) ? kAxes[axis] : "?";
}

int InputRecorder::PadAxisFromName(const char* name)
{
    for (int i = 0; i < 4; ++i)
        if (!strcasecmp(kAxes[i], name)) return i;
    return -1;
}
