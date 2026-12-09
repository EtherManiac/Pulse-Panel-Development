#include "patterns/legacy_bar_mix_pattern.h"

#include <FastLED.h>

namespace {
constexpr uint32_t minimumBarChangeMs = 1800;
constexpr uint32_t barChangeRangeMs = 4200;
constexpr uint32_t minimumJumpMs = 4500;
constexpr uint32_t jumpRangeMs = 5000;
constexpr uint32_t minimumDotTravelMs = 850;
constexpr uint32_t dotTravelRangeMs = 1100;
constexpr uint8_t dotTrailLength = 3;
}  // namespace

void LegacyBarMixPattern::begin(LedPanel&, const VisualContext& context) {
  randomState_ = 0xA53C9E17UL ^ (context.nowMs * 2654435761UL);
  // This is a pattern-wide choice: either every bar uses the legacy moving
  // dot treatment, or no bar does. Never mix dot and block styles in one run.
  legacyDotsMode_ = randomByte(2) == 0;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    assignBar(bar, context.nowMs);
  }
  nextJumpMs_ = context.nowMs + minimumJumpMs + randomByte(jumpRangeMs / 100U) * 100U;
}

bool LegacyBarMixPattern::update(LedPanel& panel, const VisualContext& context) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (static_cast<int32_t>(context.nowMs - bars_[bar].nextChangeMs) >= 0) {
      assignBar(bar, context.nowMs);
    }
  }

  if (static_cast<int32_t>(context.nowMs - nextJumpMs_) >= 0) {
    const uint8_t first = randomByte(LedConfig::barCount);
    const uint8_t second = static_cast<uint8_t>(
        (first + 1U + randomByte(LedConfig::barCount - 1U)) %
        LedConfig::barCount);

    if ((nextRandom() & 1U) == 0U) {
      // Move a complete style to another bar, preserving the old playlist's
      // tendency to make the composition jump without a hard frame flash.
      const BarStyle moved = bars_[first];
      bars_[first] = bars_[second];
      bars_[second] = moved;
    } else {
      // Reassign one bar entirely so its mode, palette, phase, and timing all
      // change together.
      assignBar(second, context.nowMs);
    }
    nextJumpMs_ = context.nowMs + minimumJumpMs +
                  randomByte(jumpRangeMs / 100U) * 100U;
  }

  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (legacyDotsMode_) {
      renderDotBar(panel, bar, context.nowMs);
    } else {
      renderBar(panel, bar);
    }
  }
  return false;
}

void LegacyBarMixPattern::assignBar(uint8_t bar, uint32_t nowMs) {
  BarStyle& style = bars_[bar];
  style.solid = randomByte(2) == 0;
  style.colorCount = style.solid ? 1U : static_cast<uint8_t>(2U + randomByte(2));
  style.phase = randomByte(3);
  for (uint8_t color = 0; color < style.colorCount; ++color) {
    style.colors[color] = randomColor();
  }
  style.dotStartedMs = nowMs;
  style.dotTravelMs = minimumDotTravelMs +
                      randomByte(dotTravelRangeMs / 50U) * 50U;
  style.nextChangeMs = nowMs + minimumBarChangeMs +
                       randomByte(barChangeRangeMs / 100U) * 100U;
}

void LegacyBarMixPattern::renderBar(LedPanel& panel, uint8_t bar) {
  const BarStyle& style = bars_[bar];
  if (style.solid) {
    panel.fillBar(bar, style.colors[0]);
    return;
  }

  // Use short coordinated blocks rather than independent LED noise. The
  // phase makes a bar's color assignment jump naturally when it is reassigned.
  for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
    const uint8_t colorIndex = static_cast<uint8_t>(
        (position / 5U + style.phase) % style.colorCount);
    panel.setBarPixel(bar, position, style.colors[colorIndex]);
  }
}

void LegacyBarMixPattern::renderDotBar(LedPanel& panel, uint8_t bar,
                                        uint32_t nowMs) {
  const BarStyle& style = bars_[bar];
  panel.fillBar(bar, CRGB::Black);

  const uint32_t elapsed = nowMs - style.dotStartedMs;
  const uint16_t position = static_cast<uint16_t>(
      (static_cast<uint32_t>(LedConfig::ledsPerBar - 1) *
       (elapsed % style.dotTravelMs)) /
      style.dotTravelMs);

  for (uint8_t tail = 0; tail <= dotTrailLength; ++tail) {
    const int16_t pixel = static_cast<int16_t>(position) - tail;
    if (pixel < 0) continue;
    CRGB scaled = style.colors[0];
    const uint8_t brightness = static_cast<uint8_t>(
        (255U * (dotTrailLength + 1U - tail)) / (dotTrailLength + 1U));
    scaled.nscale8_video(brightness);
    panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(pixel), scaled);
  }
}

uint32_t LegacyBarMixPattern::nextRandom() {
  randomState_ = randomState_ * 1664525UL + 1013904223UL;
  return randomState_;
}

uint8_t LegacyBarMixPattern::randomByte(uint8_t limit) {
  if (limit == 0) return 0;
  return static_cast<uint8_t>(nextRandom() % limit);
}

CRGB LegacyBarMixPattern::randomColor() {
  const uint8_t hue = static_cast<uint8_t>(nextRandom() & 0xFFU);
  const uint8_t saturation = static_cast<uint8_t>(205U + randomByte(51));
  const uint8_t brightness = static_cast<uint8_t>(105U + randomByte(111));
  CRGB color;
  hsv2rgb_rainbow(CHSV(hue, saturation, brightness), color);
  return color;
}
