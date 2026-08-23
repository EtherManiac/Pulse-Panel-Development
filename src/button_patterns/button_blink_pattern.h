#pragma once
#include "button_patterns/button_led_pattern.h"

class ButtonBlinkPattern final : public ButtonLedPattern {
 public:
  ButtonBlinkPattern(uint32_t onTimeMs, uint32_t offTimeMs,
                     uint8_t ledMask = ButtonLedBank::allLedsMask);
  void begin(ButtonLedBank& leds, const VisualContext& context) override;
  bool update(ButtonLedBank& leds, const VisualContext& context) override;

 private:
  void render(ButtonLedBank& leds);
  uint32_t onTimeMs_;
  uint32_t offTimeMs_;
  uint32_t lastTransitionMs_ = 0;
  bool isOn_ = false;
  uint8_t ledMask_;
};
