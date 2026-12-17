#include "HapticFeedback.h"
#include "../Util/PortSettings.h"

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include "../Platform/Input/SdlGamepadInput.h"
#endif

// "Weak" keeps the presets' feel (duration, motor balance) at a bit under
// half the force. Same factor as HAPTIC_WEAK_SCALE in gamepad-bridge.js.
static const float kWeakScale = 0.45f;

bool HapticFeedback::s_Loaded = false;
int HapticFeedback::s_Level = HapticLevel_Strong;

void HapticFeedback::LoadLevel()
{
    if (s_Loaded) return;
    s_Loaded = true;
    s_Level = PortSettings::GetInt("rumble", HapticLevel_Strong);
    if (s_Level < HapticLevel_Off || s_Level > HapticLevel_Strong) s_Level = HapticLevel_Strong;
    ApplyLevelToBrowser();
}

void HapticFeedback::ApplyLevelToBrowser()
{
#ifdef __EMSCRIPTEN__
    // gamepad-bridge.js also buzzes on its own (menu navigation), so it gets
    // the setting too and scales every effect itself.
    EM_ASM({
        if (typeof setHapticEnabled === 'function') setHapticEnabled($0 > 0);
        if (typeof setHapticStrength === 'function') setHapticStrength($0);
    }, s_Level);
#endif
}

int HapticFeedback::GetLevel()
{
    LoadLevel();
    return s_Level;
}

void HapticFeedback::SetLevel(int level)
{
    if (level < HapticLevel_Off || level > HapticLevel_Strong) level = HapticLevel_Strong;
    s_Loaded = true;
    s_Level = level;
    PortSettings::SetInt("rumble", level);
    ApplyLevelToBrowser();
#ifndef __EMSCRIPTEN__
    if (level == HapticLevel_Off) SdlGamepadInput::Rumble(0, 0.0f, 0.0f);   // stop a running one
#endif
}

void HapticFeedback::Trigger(HapticPreset preset, int gamepadIndex)
{
    if (!IsEnabled()) return;

#ifdef __EMSCRIPTEN__
    const char* presetName = nullptr;
    switch (preset)
    {
        case HapticPreset::Light:     presetName = "light"; break;
        case HapticPreset::Medium:    presetName = "medium"; break;
        case HapticPreset::Heavy:     presetName = "heavy"; break;
        case HapticPreset::Damage:    presetName = "damage"; break;
        case HapticPreset::Death:     presetName = "death"; break;
        case HapticPreset::Explosion: presetName = "explosion"; break;
        case HapticPreset::Pickup:    presetName = "pickup"; break;
        case HapticPreset::Attack:    presetName = "attack"; break;
        case HapticPreset::Jump:      presetName = "jump"; break;
        case HapticPreset::Step:      presetName = "step"; break;
        default: return;
    }

    // The strength is applied by gamepad-bridge.js (setHapticStrength).
    EM_ASM({
        if (typeof triggerHaptic === 'function') {
            triggerHaptic($0, UTF8ToString($1));
        }
    }, gamepadIndex, presetName);
#else
    // Same preset table as Build_Release/gamepad-bridge.js (HAPTIC_PRESETS).
    struct Preset { int durationMs; float weak; float strong; };
    Preset p;
    switch (preset)
    {
        case HapticPreset::Light:     p = {110, 0.6f, 0.6f}; break;
        case HapticPreset::Medium:    p = {130, 0.6f, 0.75f}; break;
        case HapticPreset::Heavy:     p = {180, 0.9f, 0.95f}; break;
        case HapticPreset::Damage:    p = {240, 0.7f, 1.0f}; break;
        case HapticPreset::Death:     p = {1000, 1.0f, 1.0f}; break;
        case HapticPreset::Explosion: p = {340, 1.0f, 1.0f}; break;
        case HapticPreset::Pickup:    p = {120, 0.6f, 0.65f}; break;
        case HapticPreset::Attack:    p = {130, 0.6f, 0.85f}; break;
        case HapticPreset::Jump:      p = {120, 0.6f, 0.7f}; break;
        case HapticPreset::Step:      p = {110, 0.6f, 0.6f}; break;
        default: return;
    }
    TriggerCustom(p.durationMs, p.weak, p.strong, gamepadIndex);
#endif
}

void HapticFeedback::TriggerCustom(int durationMs, float weakMagnitude, float strongMagnitude, int gamepadIndex)
{
    if (!IsEnabled()) return;

#ifdef __EMSCRIPTEN__
    // The strength is applied by gamepad-bridge.js (setHapticStrength).
    EM_ASM({
        if (typeof triggerHapticCustom === 'function') {
            triggerHapticCustom($0, $1, $2, $3);
        }
    }, gamepadIndex, durationMs, weakMagnitude, strongMagnitude);
#else
    (void)gamepadIndex;
    if (s_Level == HapticLevel_Weak)
    {
        weakMagnitude *= kWeakScale;
        strongMagnitude *= kWeakScale;
    }
    SdlGamepadInput::Rumble(durationMs, weakMagnitude, strongMagnitude);
#endif
}

void HapticFeedback::SetEnabled(bool enabled)
{
    SetLevel(enabled ? HapticLevel_Strong : HapticLevel_Off);
}

bool HapticFeedback::IsEnabled()
{
    return GetLevel() != HapticLevel_Off;
}
