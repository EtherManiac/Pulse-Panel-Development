#include "patterns/arcade_events.h"

#include <math.h>

namespace ArcadeEvents {
namespace {
using namespace Jackpot;
constexpr float center = (LedConfig::ledsPerBar - 1) * 0.5f;
constexpr CRGB reelColors[] = {
    CRGB(255, 45, 95), CRGB(35, 120, 255), CRGB(65, 235, 110),
    CRGB(170, 75, 250), CRGB(255, 190, 35), CRGB(25, 205, 220)};
constexpr CRGB winner(255, 215, 65), highlight(255, 245, 180);
constexpr uint8_t colors = sizeof(reelColors) / sizeof(reelColors[0]);
static_assert(sizeof(lockMs) / sizeof(lockMs[0]) == LedConfig::barCount,
              "Each physical reel needs a lock time");
static_assert(blockHeight && winningHeight && bandThickness, "Heights must be positive");

float unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

CRGB scaled(CRGB color, float level) {
  color.nscale8(static_cast<uint8_t>(255.0f * unit(level) + 0.5f));
  return color;
}

CRGB blendColor(CRGB a, CRGB b, float fraction) {
  return CRGB::blend(a, b, static_cast<uint8_t>(255.0f * unit(fraction)));
}

void reel(LedPanel& panel, uint8_t bar, uint16_t ms) {
  // Integrate the speed backwards from the lock. The winning symbol is
  // always centered at zero remaining travel, independent of frame rate.
  const float remaining = ms < lockMs[bar] ? lockMs[bar] - ms : 0;
  // The final bump to full gold marks the chime even when the remaining
  // movement is already too small to resolve on a single LED.
  const float goldLevel = (lineBrightness / 255.0f) * (remaining > 0 ? 0.76f : 1.0f);
  const float brake = decelerationMs;
  const float travelMs = remaining < brake
      ? remaining * remaining / (2.0f * brake)
      : remaining - 0.5f * brake;
  const float travel = travelMs * 0.001f * reelSpeed * (1.0f + 0.065f * bar);
  constexpr int pitch = blockHeight + separator;
  const float settle = unit(1.0f - travel / pitch);
  const float halfWin = 0.5f * (blockHeight + (winningHeight - blockHeight) * settle);
  for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
    const float offset = row - center - travel;
    const int symbol = static_cast<int>(floorf(offset / pitch + 0.5f));
    const float distance = fabsf(offset - symbol * pitch);
    const float coverage = unit(0.5f * blockHeight + 0.5f - distance);
    CRGB color = CRGB::Black;
    if (symbol != 0 && coverage > 0 && settle < 1.0f) {
      const int index = (symbol % colors + colors + bar * 2) % colors;
      color = scaled(reelColors[index], coverage * (1.0f - settle));
    }
    const float win = unit(halfWin + 0.5f - fabsf(offset));
    if (win > 0) color = scaled(winner, win * goldLevel);
    panel.setBarPixel(bar, row, color);
  }
}

void winningBurst(LedPanel& panel, uint16_t ms) {
  const float p = float(ms - burstMs) / (rainbowMs - burstMs);
  const float extent = 0.5f * winningHeight +
      (center + 3.0f - 0.5f * winningHeight) * p;
  const CRGB core = blendColor(scaled(winner, lineBrightness / 255.0f),
                               highlight, p * 3.0f);
  for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
    const float d = fabsf(row - center);
    const float edge = unit((extent + 0.5f - d) / (1.0f + 2.0f * p));
    const CRGB color = scaled(blendColor(core, winner, p * d / center), edge);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      panel.setBarPixel(bar, row, color);
    }
  }
}

void celebration(LedPanel& panel, uint16_t ms) {
  // Crossfade between a diagonal sweep and bands expanding from the center.
  const uint16_t age = ms - rainbowMs;
  const float travel = age * 0.001f * bandSpeed;
  const float expand = unit((age - 560.0f) / 240.0f) -
                       unit((age - 1500.0f) / 240.0f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = bar - 2.0f;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float y = row - center;
      const float sweep = y + 6.6f * x;
      const float radial = fabsf(y) + 4.0f * fabsf(x);
      const float phase = sweep + (radial - sweep) * expand - travel;
      const int hue = static_cast<int>(phase * (256.0f / (6 * bandThickness)));
      const CRGB color = CHSV(static_cast<uint8_t>(hue), 255, 185);
      panel.setBarPixel(bar, row, color);
    }
  }

  // Short descending gold bands cascade from reel to reel on the chimes.
  for (uint8_t i = 0; i < sizeof(chimeMs) / sizeof(chimeMs[0]); ++i) {
    if (ms < chimeMs[i]) break;
    const uint16_t since = ms - chimeMs[i];
    if (since >= 220) continue;
    const uint8_t bar = i % LedConfig::barCount;
    const float pos = (LedConfig::ledsPerBar - 1) * (1.0f - since / 220.0f);
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float d = fabsf(row - pos);
      if (d >= 6.0f) continue;
      const CRGB gold = blendColor(highlight, winner, d / 3.0f);
      panel.setBarPixel(bar, row, blendColor(panel.barPixel(bar, row), gold,
                                           (6.0f - d) / 2.0f));
    }
  }
}

void finale(LedPanel& panel, uint16_t ms) {
  const float p = float(ms - finaleMs) / (durationMs - finaleMs);
  const float burst = unit(1.0f - p * 3.4f);
  const float decay = unit((p - 0.28f) / 0.72f);
  const float level = (finaleBrightness / 255.0f) *
                      (1.0f - decay * decay * (3.0f - 2.0f * decay));
  for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
    const float glow = 1.0f - fabsf(row - center) / center;
    const CRGB base = blendColor(winner, highlight, glow * glow);
    const CRGB color = scaled(blendColor(base, CRGB(255, 252, 224), burst),
                              level * (burst + (1.0f - burst) * (0.32f + 0.48f * glow)));
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      panel.setBarPixel(bar, row, color);
    }
  }
}
}  // namespace

bool jackpot(LedPanel& panel, uint32_t elapsedMs) {
  using namespace Jackpot;
  const int32_t ms = static_cast<int32_t>(elapsedMs) + timingOffsetMs;
  if (elapsedMs >= durationMs || ms < 0 || ms >= durationMs) {
    panel.clear();
    return elapsedMs >= durationMs;
  }
  if (ms < burstMs) {
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) reel(panel, bar, ms);
  } else if (ms < rainbowMs) {
    winningBurst(panel, ms);
  } else if (ms < finaleMs) {
    celebration(panel, ms);
  } else {
    finale(panel, ms);
  }
  return false;
}
}  // namespace ArcadeEvents
