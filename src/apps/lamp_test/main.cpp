#include <Arduino.h>
#include "led/led_panel.h"
#include "patterns/blink_pattern.h"

namespace {
LedPanel panel;
BlinkPattern whiteBlink(CRGB::White, 500, 500);
AudioState audioState;
ControlState controlState;
}
void setup() {
  panel.begin();
  const VisualContext context{millis(), audioState, controlState};
  whiteBlink.begin(panel, context);
  panel.showIfDirty();
}
void loop() {
  const VisualContext context{millis(), audioState, controlState};
  whiteBlink.update(panel, context);
  panel.showIfDirty();
}
