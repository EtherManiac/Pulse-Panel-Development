#include "patterns/arcade_events.h"

#include <math.h>

namespace ArcadeEvents {
namespace {
using namespace Glitch;
constexpr CRGB teal(35, 190, 180), dimTeal(8, 40, 45), faultWhite(225, 240, 255);
constexpr CRGB channels[] = {
    CRGB(255, 25, 75), CRGB(50, 255, 120), CRGB(35, 90, 255)};
constexpr float center = (LedConfig::ledsPerBar - 1) * 0.5f;
static_assert(blockSize > 0 && maxCoveragePercent <= 100 && signalLossPercent <= 100,
              "Check Glitch block size and percentages");
static_assert(collapseMs > 0 && crashMs + crashFlashMs <= lineMs &&
              collapseMs <= lineMs - crashMs && lineMs < blackoutMs,
              "Check CRT shutdown timings");

float unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

CRGB scaled(CRGB color, uint8_t intensity) {
  color.nscale8(intensity);
  return color;
}

// The pristine boundary can be sampled at either the live time or a cue's
// start time. Freezing a region needs no saved pixels.
float boundary(uint16_t ms, uint8_t bar) {
  const uint8_t phase = static_cast<uint8_t>(ms * 256UL / 1800U);
  return 14.0f + sin8(phase) * (32.0f / 255.0f) - 1.5f * abs(int(bar) - 2);
}

CRGB statusPixel(float distance) {
  const float level = unit(0.5f - distance * 0.18f);
  const float rim = unit(1.0f - fabsf(distance) / 3.0f);
  return CRGB::blend(dimTeal, teal, static_cast<uint8_t>(153 * level + 102 * rim));
}

const Cue* currentCue(uint16_t ms) {
  for (const Cue& cue : cues) {
    if (ms < cue.startMs) break;
    if (ms - cue.startMs < cue.durationMs) return &cue;
  }
  return nullptr;
}

void corrupt(LedPanel& panel, const Cue& cue, uint16_t ms) {
  const uint8_t height = min<uint16_t>(cue.rows,
      LedConfig::ledsPerBar * maxCoveragePercent / 100U);
  const bool critical = cue.startMs >= criticalMs;
  const bool finalFault = cue.startMs >= instabilityMs;
  // Hold each rectangular fault for several frames within its cue.
  const uint8_t step = (ms - cue.startMs) / (finalFault ? 66U : 100U);
  const uint8_t block = blockSize * (critical && !(cue.faults & Split) ? 2 : 1);
  for (uint8_t i = 0; i < cue.bars; ++i) {
    const uint8_t bar = cue.firstBar + i;
    const float live = boundary(ms, bar);
    const float held = (cue.faults & Freeze) ? boundary(cue.startMs, bar) : live;
    const int direction = (i + (critical ? step : 0)) % 2 ? -1 : 1;
    const int shift = (cue.faults & Shift) ? direction * displacement : 0;
    const bool lost = (cue.faults & Loss) &&
        (i == (critical ? step % cue.bars : 0) || (finalFault && i == 4));
    for (uint8_t j = 0; j < height; ++j) {
      const uint8_t row = cue.firstRow + j;
      const float d = row - held - shift;
      CRGB color = statusPixel(d);
      if (cue.faults & Split) {
        // Separate the three copies of the boundary in space. Extend the
        // channel displacement and the thickness of each slice as faults grow.
        const int spread = critical ? 9 : (cue.bars == 5 ? 7 : 4);
        const float local = d + direction * (critical ? 5 : 2);
        for (int channel = 0; channel < 3; ++channel) {
          if (fabsf(local - (channel - 1) * spread) < spread * 0.5f) {
            color = scaled(channels[channel], rgbIntensity);
          }
        }
      }
      if (cue.faults & Blocks) {
        const uint8_t region = j / block;
        const uint8_t code = region * 3 + i * 2 + step;
        if (cue.bars == 1 || code % 5 < (critical ? 3 : 2)) {
          if (code % 6 == 0) color = scaled(faultWhite, 152);
          else if (code % 6 == 1) color = CRGB::Black;
          else color = scaled(channels[(region + step + i) % 3], rgbIntensity);
        }
      }
      if (lost) color = scaled(color, 255U * (100 - signalLossPercent) / 100U);
      panel.setBarPixel(bar, row, color);
    }
  }
}

void shutdown(LedPanel& panel, uint16_t ms) {
  constexpr uint16_t collapseStart = lineMs - collapseMs;
  const float vertical = unit((float(ms) - collapseStart) / collapseMs);
  const float horizontal = unit((float(ms) - lineMs) / (blackoutMs - lineMs));
  const float halfHeight = 1.0f + (center - 0.5f) * (1.0f - vertical);
  const float halfWidth = 2.5f * (1.0f - horizontal);
  const bool flash = ms - crashMs < crashFlashMs;
  panel.clear();
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float width = unit(halfWidth + 0.5f - abs(int(bar) - 2));
    if (width == 0) continue;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float height = unit(halfHeight + 0.5f - fabsf(row - center));
      if (height == 0) continue;
      // A single torn frame, then an unbroken collapsing raster.
      const bool tear = flash && ((row + 3 * bar) % 17 < 3);
      const float level = flash ? (tear ? 0.28f : 1.0f) :
          (0.48f + 0.42f * vertical) * (1.0f - horizontal);
      const uint8_t intensity = static_cast<uint8_t>(crashBrightness * level * width * height);
      panel.setBarPixel(bar, row, scaled(faultWhite, intensity));
    }
  }
}
}  // namespace

bool glitch(LedPanel& panel, uint32_t elapsedMs) {
  using namespace Glitch;
  const int32_t ms = static_cast<int32_t>(elapsedMs) + timingOffsetMs;
  if (elapsedMs >= durationMs || ms < 0 || ms >= blackoutMs) {
    panel.clear();
    return elapsedMs >= durationMs;
  }
  if (ms >= crashMs) {
    shutdown(panel, ms);
    return false;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float edge = boundary(ms, bar);
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      panel.setBarPixel(bar, row, statusPixel(row - edge));
    }
  }
  const Cue* cue = currentCue(ms);
  if (cue) corrupt(panel, *cue, ms);
  return false;
}
}  // namespace ArcadeEvents
