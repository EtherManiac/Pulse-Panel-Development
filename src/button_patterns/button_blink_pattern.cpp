#include "button_patterns/button_blink_pattern.h"

ButtonBlinkPattern::ButtonBlinkPattern(uint32_t onTimeMs, uint32_t offTimeMs,
                                       uint8_t ledMask)
    : onTimeMs_(onTimeMs), offTimeMs_(offTimeMs), ledMask_(ledMask) {}

void ButtonBlinkPattern::begin(ButtonLedBank& leds,
                               const VisualContext& context) {
  isOn_ = true;
  lastTransitionMs_ = context.nowMs;
  render(leds);
}

bool ButtonBlinkPattern::update(ButtonLedBank& leds,
                                const VisualContext& context) {
  const uint32_t interval = isOn_ ? onTimeMs_ : offTimeMs_;
  if (context.nowMs - lastTransitionMs_ < interval) return false;
  isOn_ = !isOn_;
  lastTransitionMs_ = context.nowMs;
  render(leds);
  return !isOn_;
}

void ButtonBlinkPattern::render(ButtonLedBank& leds) {
  leds.setMask(isOn_ ? ledMask_ : 0);
}
