#pragma once

// Unfinished modes are unavailable in public builds, including pre-releases.
// Developers can explicitly enable them in their own test builds.
#ifndef RECLAW_ENABLE_NEW_MODES
#define RECLAW_ENABLE_NEW_MODES 0
#endif

namespace ReclawFeatures
{
    constexpr bool NewModes = RECLAW_ENABLE_NEW_MODES != 0;
}
