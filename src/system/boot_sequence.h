#pragma once

#include "led/led_panel.h"

// Pulse Ignition runs only before the first app starts on power-up/reset.
namespace BootSequence {
// The supplied MP3 has ~40 ms of lead-in before its 3020 ms impact timeline.
// Increase to delay the visual if the physical panel leads the sound.
constexpr int32_t playbackOffsetMs = 40;
constexpr uint32_t startTimeoutMs = 300;
constexpr uint32_t impactMs = 3020;
constexpr uint32_t animationMs = 5200;
constexpr uint32_t fadeOutMs = 750;
constexpr uint32_t tailToleranceMs = 350;
constexpr uint32_t darkMs = 300;
constexpr uint32_t appFadeMs = 700;

void drawFrame(LedPanel& panel, uint32_t elapsedMs);
}  // namespace BootSequence
