#include "patterns/thunderstorm_event.h"

#include "config/led_config.h"

namespace {
// Bars are numbered 1..5 from the left. Endpoints are inclusive percentages
// measured down from the top. LedPanel handles the wiring reversal.
struct Segment {
  uint8_t bar;
  uint8_t top;
  uint8_t bottom;
  bool branch;
};

constexpr Segment boltA[] = {
    {4, 0, 28, false}, {3, 25, 55, false}, {2, 52, 78, false},
    {3, 75, 100, false}, {5, 20, 38, true}};
constexpr Segment boltB[] = {
    {2, 0, 25, false}, {3, 22, 52, false}, {2, 49, 85, false}};
constexpr Segment boltC[] = {
    {5, 0, 32, false}, {4, 29, 58, false}, {3, 55, 90, false}};
constexpr Segment boltD[] = {
    {3, 0, 22, false}, {2, 19, 47, false}, {3, 44, 70, false}};

struct Strike {
  uint16_t startMs;
  uint16_t fadeMs;
  uint16_t endMs;
  uint8_t brightnessPercent;
  CRGB core;
  const Segment* mask;
  uint8_t count;
};

// Absolute playback times already include the intended lead over thunder.
// Thunder onsets (1730, 2590, 3000, 11770 ms) have no visual triggers.
constexpr Strike strikes[] = {
    {930, 1180, 1380, 100, CRGB(255, 255, 255), boltA, sizeof(boltA) / sizeof(Segment)},
    {1990, 2070, 2240, 85, CRGB(225, 240, 255), boltB, sizeof(boltB) / sizeof(Segment)},
    {2400, 2480, 2650, 85, CRGB(225, 240, 255), boltC, sizeof(boltC) / sizeof(Segment)},
    {10970, 11070, 11320, 60, CRGB(155, 200, 255), boltD, sizeof(boltD) / sizeof(Segment)},
};
constexpr uint16_t skyFadeStartMs = 1010;
constexpr uint16_t skyFadeEndMs = 1100;
constexpr CRGB skyColor(225, 240, 255);
constexpr CRGB branchColor(200, 228, 255);
constexpr CRGB afterglow(70, 130, 255);

constexpr uint16_t logicalRow(uint8_t percentDown) {
  constexpr uint16_t top = LedConfig::ledsPerBar - 1U;
  return top - (top * percentDown + 50U) / 100U;
}

CRGB atBrightness(CRGB color, uint8_t percent) {
  const uint16_t peak = ThunderstormConfig::maximumFlashBrightness;
  color.nscale8_video((peak * percent + 50U) / 100U);
  return color;
}

void renderLightning(LedPanel& panel, int32_t timeMs) {
  for (const Strike& strike : strikes) {
    if (timeMs < strike.startMs || timeMs >= strike.endMs) continue;

    if (strike.mask == boltA && timeMs < skyFadeEndMs) {
      const uint8_t opacity = timeMs <= skyFadeStartMs ? 255U :
          (skyFadeEndMs - timeMs) * 255U / (skyFadeEndMs - skyFadeStartMs);
      const CRGB sky = atBrightness(skyColor, 100);
      for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
        for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
          const CRGB rain = panel.barPixel(bar, row);
          panel.setBarPixel(bar, row, CRGB::blend(rain, sky, opacity));
        }
      }
    }

    // Every segment shares one fade. Cool the bolt during the first half
    // while blending the entire silhouette back into the live rain.
    const uint8_t fade = timeMs <= strike.fadeMs ? 0U :
        (timeMs - strike.fadeMs) * 255U / (strike.endMs - strike.fadeMs);
    const uint8_t tint = fade < 128U ? fade * 2U : 255U;
    const CRGB core = atBrightness(CRGB::blend(strike.core, afterglow, tint),
                                   strike.brightnessPercent);
    const CRGB branch = atBrightness(CRGB::blend(branchColor, afterglow, tint), 85);
    for (uint8_t i = 0; i < strike.count; ++i) {
      const Segment& segment = strike.mask[i];
      const uint8_t bar = segment.bar - 1U;
      const uint16_t top = logicalRow(segment.top);
      const CRGB& color = segment.branch ? branch : core;
      for (uint16_t row = logicalRow(segment.bottom); row <= top; ++row) {
        // Maximum blending keeps the dimmer branch inside the bright sky.
        panel.blendBarPixelByMaximum(bar, row,
            CRGB::blend(color, panel.barPixel(bar, row), fade));
      }
    }
    return;
  }
}

uint8_t scale(uint8_t value, uint16_t numerator, uint16_t denominator) {
  return static_cast<uint8_t>(static_cast<uint16_t>(value) * numerator /
                              denominator);
}
}  // namespace

void ThunderstormEvent::begin(LedPanel& panel) {
  active_ = false;
  audioExpected_ = false;
  panel.clear();
}

void ThunderstormEvent::trigger(uint32_t nowMs, bool audioStarted) {
  startedMs_ = nowMs;
  audioExpected_ = audioStarted;
  active_ = true;
}

void ThunderstormEvent::cancel() {
  active_ = false;
  audioExpected_ = false;
}

uint32_t ThunderstormEvent::elapsedMs(uint32_t nowMs) const {
  int32_t adjusted = static_cast<int32_t>(nowMs - startedMs_);
  adjusted += ThunderstormConfig::globalTimingOffsetMs;
  return adjusted <= 0 ? 0U : static_cast<uint32_t>(adjusted);
}

bool ThunderstormEvent::update(LedPanel& panel, uint32_t nowMs,
                               bool audioPlaying) {
  if (!active_) return false;
  const uint32_t elapsed = elapsedMs(nowMs);
  if (elapsed >= totalDurationMs ||
      (audioExpected_ && !audioPlaying && elapsed > 1000U)) {
    active_ = false;
    panel.clear();
    return true;
  }

  panel.clear();
  renderAmbient(panel, nowMs, elapsed);
  const int32_t lightningMs = static_cast<int32_t>(elapsed) +
                              ThunderstormConfig::lightningTimingOffsetMs;
  renderLightning(panel, lightningMs);
  if (elapsed > 13200U) {
    const uint16_t remaining = static_cast<uint16_t>(totalDurationMs - elapsed);
    const uint8_t fade = static_cast<uint8_t>(remaining * 255U /
                                              (totalDurationMs - 13200U));
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
        CRGB color = panel.barPixel(bar, row);
        color.nscale8_video(fade);
        panel.setBarPixel(bar, row, color);
      }
    }
  }
  return false;
}

void ThunderstormEvent::renderAmbient(LedPanel& panel, uint32_t nowMs,
                                      uint32_t elapsed) {
  const uint32_t slowTime = nowMs / 90U;
  const uint8_t fade = elapsed > 13200U
                           ? static_cast<uint8_t>((totalDurationMs - elapsed) *
                                                  255U / (totalDurationMs - 13200U))
                           : 255U;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const uint32_t value = hash(slowTime + bar * 97U + row * 17U);
      const uint8_t cloud = static_cast<uint8_t>(value & 0x1FU);
      const uint8_t brightness = scale(static_cast<uint8_t>(3U + cloud / 5U),
                                       fade, 255U);
      CRGB color(3U + brightness / 3U, 6U + brightness / 2U,
                 18U + brightness);
      panel.setBarPixel(bar, row, color);
    }
  }
}

uint32_t ThunderstormEvent::hash(uint32_t value) {
  value ^= value >> 16;
  value *= 0x7FEB352DUL;
  value ^= value >> 15;
  value *= 0x846CA68BUL;
  return value ^ (value >> 16);
}
