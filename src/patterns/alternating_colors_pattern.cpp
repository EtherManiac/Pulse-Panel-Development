#include "patterns/alternating_colors_pattern.h"

AlternatingColorsPattern::AlternatingColorsPattern(CRGB first, CRGB second,
                                                   uint32_t halfCycleMs,
                                                   uint8_t barMask)
    : first_(first), second_(second), halfCycleMs_(halfCycleMs), barMask_(barMask) {}
void AlternatingColorsPattern::begin(LedPanel& panel, const VisualContext& context) {
  flipped_ = false;
  lastTransitionMs_ = context.nowMs;
  render(panel);
}
bool AlternatingColorsPattern::update(LedPanel& panel, const VisualContext& context) {
  if (context.nowMs - lastTransitionMs_ < halfCycleMs_) return false;
  lastTransitionMs_ = context.nowMs;
  flipped_ = !flipped_;
  render(panel);
  return !flipped_;
}
void AlternatingColorsPattern::render(LedPanel& panel) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barMask_ & (1U << bar))) continue;
    for (uint16_t pos = 0; pos < LedConfig::ledsPerBar; ++pos) {
      const bool useFirst = ((pos & 1U) == 0U) != flipped_;
      panel.setBarPixel(bar, pos, useFirst ? first_ : second_);
    }
  }
}
