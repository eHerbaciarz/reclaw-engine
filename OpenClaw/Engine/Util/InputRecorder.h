#ifndef __INPUTRECORDER_H__
#define __INPUTRECORDER_H__
// Records what the player presses in a level (config.xml
// <GlobalOptions><RecordInput>1</RecordInput>) as a script for the tester:
//   RECLAW_AUTOPLAY=rec_....txt ./openclaw
// plays it back on the desktop build, step by step (see Autoplay.cpp: "@N",
// "waitplay", "pad"). Written to save/rec_<level>_<n>.txt and, line by line,
// to the log as "[rec] ..." (PS2: the log only - scripts/rec_from_log.py).
#include <SDL2/SDL.h>
#include <cstdint>

struct AppEvent;

namespace InputRecorder
{
    bool Enabled();
    void Tick();                            // once per logic step, before the update
    void OnSdlEvent(const SDL_Event& e);    // keyboard events from the player
    void OnAppEvent(const AppEvent& e);     // pad events from the player
    void OnKeyThisStep(SDL_Keycode key, bool down);   // a key used in the step running now (Windows mirror)
    void Flush();

    // The level runs with Claw in it and has finished opening (the roll):
    // step 0 of a recording / of "waitplay". pClaw: Claw's position.
    bool LevelPlayable(double* pX, double* pY);

    // GamepadButton / GamepadAxis <-> names used in the scripts ("A", "DPadLeft", "LeftStickX")
    const char* PadButtonName(int button);
    int PadButtonFromName(const char* name);   // -1 if unknown
    const char* PadAxisName(int axis);
    int PadAxisFromName(const char* name);
}
#endif
