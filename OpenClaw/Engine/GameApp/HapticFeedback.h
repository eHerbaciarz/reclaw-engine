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

// Controller vibration strength, Options > Controls (saved in
// port_settings.txt as rumble=0/1/2).
enum HapticLevel
{
    HapticLevel_Off = 0,
    HapticLevel_Weak = 1,
    HapticLevel_Strong = 2   // the preset values as they are (default)
};

class HapticFeedback
{
public:
    static void Trigger(HapticPreset preset, int gamepadIndex = 0);
    static void TriggerCustom(int durationMs, float weakMagnitude, float strongMagnitude, int gamepadIndex = 0);
    static void SetEnabled(bool enabled);
    static bool IsEnabled();

    static int GetLevel();
    static void SetLevel(int level);

private:
    static void LoadLevel();
    static void ApplyLevelToBrowser();

    static bool s_Loaded;
    static int s_Level;
};

#endif // HAPTICFEEDBACK_H_
