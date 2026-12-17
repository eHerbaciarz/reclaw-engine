#include "HapticFeedback.h"
#include "../Util/PortSettings.h"

#include <algorithm>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include "../Platform/Input/SdlGamepadInput.h"
#endif

bool HapticFeedback::s_Loaded = false;
bool HapticFeedback::s_Enabled = true;
int HapticFeedback::s_Strength = HapticFeedback::kMaxStrength;

static int ClampStrength(int percent)
{
    // (whole steps, like the volume sliders)
    percent = ((percent + HapticFeedback::kStrengthStep / 2) / HapticFeedback::kStrengthStep) * HapticFeedback::kStrengthStep;
    return std::max((int)HapticFeedback::kMinStrength, std::min((int)HapticFeedback::kMaxStrength, percent));
}

void HapticFeedback::Load()
{
    if (s_Loaded) return;
    s_Loaded = true;
    s_Enabled = PortSettings::GetBool("rumble", true);
    s_Strength = ClampStrength(PortSettings::GetInt("rumble_strength", kMaxStrength));
    ApplyToBrowser();
}

void HapticFeedback::ApplyToBrowser()
{
#ifdef __EMSCRIPTEN__
    // gamepad-bridge.js also buzzes on its own (menu navigation), so it gets
    // the setting too and scales every effect itself.
    EM_ASM({
        if (typeof setHapticEnabled === 'function') setHapticEnabled($0 != 0);
        if (typeof setHapticStrength === 'function') setHapticStrength($1);
    }, s_Enabled ? 1 : 0, s_Strength);
#endif
}

void HapticFeedback::SetEnabled(bool enabled)
{
    Load();
    s_Enabled = enabled;
    PortSettings::SetBool("rumble", enabled);
    ApplyToBrowser();
#ifndef __EMSCRIPTEN__
    if (!enabled) SdlGamepadInput::Rumble(0, 0.0f, 0.0f);   // stop a running one
#endif
}

bool HapticFeedback::IsEnabled()
{
    Load();
    return s_Enabled;
}

int HapticFeedback::GetStrength()
{
    Load();
    return s_Strength;
}

void HapticFeedback::SetStrength(int percent)
{
    Load();
    s_Strength = ClampStrength(percent);
    PortSettings::SetInt("rumble_strength", s_Strength);
    ApplyToBrowser();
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
    const float scale = s_Strength / 100.0f;
    SdlGamepadInput::Rumble(durationMs, weakMagnitude * scale, strongMagnitude * scale);
#endif
}
