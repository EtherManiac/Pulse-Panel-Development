#pragma once
#include <Arduino.h>

namespace LedConfig {
constexpr uint8_t barCount = 5;
constexpr uint16_t ledsPerBar = 60;
constexpr uint16_t ledCount = barCount * ledsPerBar;
constexpr uint8_t defaultBrightness = 40;
// Logical position 0 stays at the bottom regardless of physical wiring.
constexpr bool reversedBars[barCount] = {false, true, false, true, false};
}  // namespace LedConfig
