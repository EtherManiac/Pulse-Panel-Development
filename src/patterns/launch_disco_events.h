#pragma once

#include "led/led_panel.h"

namespace LaunchDiscoEvents {
// Milliseconds since the effect track's initial buffer fill.
bool rocketLaunch(LedPanel& panel, uint32_t elapsedMs);
bool discoParty(LedPanel& panel, uint32_t elapsedMs);
}  // namespace LaunchDiscoEvents
