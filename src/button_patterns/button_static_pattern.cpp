#include "button_patterns/button_static_pattern.h"

ButtonStaticPattern::ButtonStaticPattern(uint8_t ledMask)
    : ledMask_(ledMask) {}

void ButtonStaticPattern::begin(ButtonLedBank& leds,
                                const VisualContext&) {
  leds.setMask(ledMask_);
}

bool ButtonStaticPattern::update(ButtonLedBank& leds,
                                 const VisualContext&) {
  // Reasserting the mask lets the pattern recover if another subsystem changes
  // an LED, while ButtonLedBank avoids redundant GPIO writes.
  leds.setMask(ledMask_);
  return false;
}
