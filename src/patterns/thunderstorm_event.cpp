#include "patterns/thunderstorm_event.h"

#include "config/led_config.h"

namespace {
constexpr ThunderstormEvent::Cue cues[] = {
    {250, 55, 500, 0, 70, 0},
    {1450, 70, 500, 1, 220, 2},
    {2350, 110, 900, 2, 255, 1},
    {2900, 65, 500, 1, 205, 3},
    {3400, 70, 550, 1, 180, 0},
    {3750, 55, 450, 1, 160, 4},
    {4350, 100, 850, 2, 140, 2},
    {5250, 60, 600, 0, 95, 4},
    {7550, 55, 550, 0, 90, 1},
    {9500, 90, 800, 2, 150, 3},
    {11850, 115, 950, 1, 255, 2},
    {12350, 75, 650, 1, 190, 0},
};
constexpr uint8_t cueCount = sizeof(cues) / sizeof(cues[0]);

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
  adjusted += globalTimingOffsetMs;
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
  for (uint8_t index = 0; index < cueCount; ++index) {
    if (elapsed < cues[index].timeMs) continue;
    const uint32_t age = elapsed - cues[index].timeMs;
    if (age <= static_cast<uint32_t>(cues[index].durationMs) +
                    cues[index].afterglowMs) {
      renderCue(panel, cues[index], age);
    }
  }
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

void ThunderstormEvent::renderCue(LedPanel& panel, const Cue& cue,
                                  uint32_t age) {
  const uint32_t flash = cue.durationMs;
  uint16_t envelope = age < flash
                          ? static_cast<uint16_t>(age * 1000U / flash)
                          : static_cast<uint16_t>(1000U -
                              (age - flash) * 1000U /
                              max<uint16_t>(1U, cue.afterglowMs));
  envelope = min<uint16_t>(1000U, envelope);
  const uint8_t brightness = scale(
      min<uint16_t>(maximumFlashBrightness,
                    static_cast<uint16_t>(cue.intensity)), envelope, 1000U);
  if (brightness == 0) return;
  const uint8_t row = static_cast<uint8_t>(35U +
      (hash(cue.timeMs * 31U) % 20U));
  const CRGB color = cue.style == 1 ? CRGB(215, 235, 255)
                                    : cue.style == 2 ? CRGB(205, 220, 255)
                                                     : CRGB(150, 175, 235);
  if (cue.style == 0) drawGlow(panel, cue.centerBar, row, 9, color, brightness);
  else if (cue.style == 1) drawBolt(panel, cue.centerBar, row, brightness,
                                    cue.timeMs * 977U);
  else drawSheet(panel, cue.centerBar, row, brightness, cue.timeMs * 977U);
}

void ThunderstormEvent::drawGlow(LedPanel& panel, int8_t centerBar,
                                 uint8_t centerRow, uint8_t radius,
                                 const CRGB& color, uint8_t brightness) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t distance = static_cast<uint8_t>(abs(centerBar - bar));
    if (distance > 2) continue;
    for (int16_t row = centerRow - radius; row <= centerRow + radius; ++row) {
      if (row < 0 || row >= LedConfig::ledsPerBar) continue;
      const uint8_t vertical = static_cast<uint8_t>(
          max<int16_t>(0, radius - abs(row - centerRow)) * 255 / radius);
      CRGB scaledColor = color;
      scaledColor.nscale8_video(scale(brightness, vertical, 255U) /
                                (distance + 1U));
      panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(row), scaledColor);
    }
  }
}

void ThunderstormEvent::drawBolt(LedPanel& panel, int8_t centerBar,
                                 uint8_t row, uint8_t brightness,
                                 uint32_t seed) {
  CRGB color(220, 240, 255);
  color.nscale8_video(brightness);
  int8_t bar = centerBar;
  int16_t position = row;
  for (uint8_t segment = 0; segment < 9; ++segment) {
    if (bar >= 0 && bar < LedConfig::barCount && position >= 0 &&
        position < LedConfig::ledsPerBar) {
      panel.blendBarPixelByMaximum(static_cast<uint8_t>(bar),
                                   static_cast<uint16_t>(position), color);
      if (position > 0) panel.blendBarPixelByMaximum(
          static_cast<uint8_t>(bar), static_cast<uint16_t>(position - 1), color);
    }
    position -= 3 + static_cast<int16_t>(hash(seed + segment) % 5U);
    const int8_t direction = (hash(seed + segment * 13U) & 1U) ? 1 : -1;
    bar = static_cast<int8_t>(constrain(bar + direction, 0,
                                        LedConfig::barCount - 1));
  }
}

void ThunderstormEvent::drawSheet(LedPanel& panel, int8_t centerBar,
                                  uint8_t row, uint8_t brightness,
                                  uint32_t seed) {
  CRGB color(190, 215, 255);
  color.nscale8_video(brightness);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t distance = static_cast<uint8_t>(abs(centerBar - bar));
    const uint8_t barBrightness = static_cast<uint8_t>(
        brightness / (1U + distance) + (hash(seed + bar) & 0x1FU));
    color.nscale8_video(barBrightness);
    for (uint16_t position = 18; position < LedConfig::ledsPerBar;
         ++position) {
      if ((hash(seed + bar * 97U + position * 11U) & 0x07U) < 5U) {
        panel.blendBarPixelByMaximum(bar, position, color);
      }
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
