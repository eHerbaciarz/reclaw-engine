#ifndef HAPTICFEEDBACK_H_
#define HAPTICFEEDBACK_H_

#include "../SharedDefines.h"

enum class HapticPreset : uint8_t
{
    Light,
    Medium,
    Heavy,
    Damage,
    Death,
    Explosion,
    Pickup,
    Attack,
    Jump,
    Step
};

// Controller vibration. Options > Controls: on / off and a strength slider
// (10-100 %, 100 = the presets as they are). Saved in port_settings.txt as
// rumble=0/1 and rumble_strength=10..100.
class HapticFeedback
{
public:
    static const int kMinStrength = 10;
    static const int kMaxStrength = 100;
    static const int kStrengthStep = 10;

    static void Trigger(HapticPreset preset, int gamepadIndex = 0);
    static void TriggerCustom(int durationMs, float weakMagnitude, float strongMagnitude, int gamepadIndex = 0);

    static void SetEnabled(bool enabled);
    static bool IsEnabled();

    static int GetStrength();
    static void SetStrength(int percent);

private:
    static void Load();
    static void ApplyToBrowser();

    static bool s_Loaded;
    static bool s_Enabled;
    static int s_Strength;
};

#endif // HAPTICFEEDBACK_H_
