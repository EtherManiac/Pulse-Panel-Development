#pragma once

#include "led/led_panel.h"

// One distance unit equals half the physical panel width (8.5 inches).
// Positive timing offsets advance visuals from the initial VS1053 buffer fill.
// Soundtrack attenuation offsets live with the file IDs in audio_config.h.
namespace CosmicEvents {
constexpr uint16_t durationMs = 10000;

namespace BlackHole {
constexpr int16_t timingOffsetMs = 0;
constexpr float tiltDegrees = 15.0f;
constexpr float aspectRatio = 2.5f;
constexpr float innerRadius = 0.40f;
constexpr float outerRadius = 0.90f;
constexpr float voidRadius = 0.245f;
constexpr float initialTurnsPerSecond = 0.18f;
constexpr float maximumTurnsPerSecond = 3.8f;
constexpr float differentialRotation = 0.55f;
constexpr float matterDensity = 1.0f;
constexpr uint16_t collapseDurationMs = 920;
constexpr uint16_t implosionMs = 7920;
constexpr uint8_t implosionBrightness = 245;
}  // namespace BlackHole

namespace Supernova {
constexpr int16_t timingOffsetMs = 0;
constexpr float initialRadius = 0.095f;
constexpr float maximumRadius = 0.82f;
constexpr float coronaThickness = 0.55f;
constexpr float initialPulseHz = 0.55f;
constexpr float maximumPulseHz = 6.0f;
constexpr float flareIntensity = 0.85f;
constexpr uint16_t explosionMs = 6000;
constexpr uint16_t explosionDurationMs = 100;
constexpr uint8_t explosionBrightness = 230;
constexpr float shockwaveSpeed = 7.0f;  // Panel half-widths per second.
constexpr float shockwaveHalfWidth = 0.23f;
constexpr uint16_t secondaryEmissionsMs[] = {6500, 6680, 6870, 7070};
constexpr uint8_t nebulaSaturation = 255;
constexpr uint8_t nebulaBrightness = 204;
constexpr float driftTurnsPerSecond = 0.095f;
}  // namespace Supernova

// Stateless frame renderers return true after clearing the final frame.
bool blackHole(LedPanel& panel, uint32_t elapsedMs);
bool supernova(LedPanel& panel, uint32_t elapsedMs);
}  // namespace CosmicEvents
