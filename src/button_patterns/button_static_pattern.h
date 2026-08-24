#pragma once
#include "button_patterns/button_led_pattern.h"

// Holds the selected button LEDs continuously on. The mask makes this useful
// later for static subsets as well as the default all-buttons-on state.
class ButtonStaticPattern final : public ButtonLedPattern {
 public:
  explicit ButtonStaticPattern(
      uint8_t ledMask = ButtonLedBank::allLedsMask);

  void begin(ButtonLedBank& leds, const VisualContext& context) override;
  bool update(ButtonLedBank& leds, const VisualContext& context) override;

 private:
  uint8_t ledMask_;
};
