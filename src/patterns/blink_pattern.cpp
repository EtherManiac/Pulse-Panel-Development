#include "patterns/blink_pattern.h"

BlinkPattern::BlinkPattern(CRGB color, uint32_t onTimeMs, uint32_t offTimeMs,
                           uint8_t barMask)
    : color_(color), onTimeMs_(onTimeMs), offTimeMs_(offTimeMs), barMask_(barMask) {}
void BlinkPattern::begin(LedPanel& panel, const VisualContext& context) {
  isOn_ = true;
  lastTransitionMs_ = context.nowMs;
  render(panel);
}
bool BlinkPattern::update(LedPanel& panel, const VisualContext& context) {
  const uint32_t interval = isOn_ ? onTimeMs_ : offTimeMs_;
  if (context.nowMs - lastTransitionMs_ < interval) return false;
  isOn_ = !isOn_;
  lastTransitionMs_ = context.nowMs;
  render(panel);
  return !isOn_;
}
void BlinkPattern::render(LedPanel& panel) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (barMask_ & (1U << bar)) panel.fillBar(bar, isOn_ ? color_ : CRGB::Black);
  }
}
