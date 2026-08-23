#pragma once
#include "button_leds/button_led_bank.h"
#include "types/visual_context.h"

class ButtonLedPattern {
 public:
  virtual ~ButtonLedPattern() = default;
  virtual void begin(ButtonLedBank& leds, const VisualContext& context) = 0;
  // Returns true whenever one complete pattern cycle finishes.
  virtual bool update(ButtonLedBank& leds, const VisualContext& context) = 0;
};
