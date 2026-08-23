#include <Arduino.h>
#include "button_leds/button_led_bank.h"
#include "button_patterns/button_blink_pattern.h"
#include "led/led_panel.h"
#include "patterns/blink_pattern.h"
#include "runtime/serial_stop_monitor.h"

namespace {
LedPanel panel;
BlinkPattern whiteBlink(CRGB::White, 500, 500);
ButtonLedBank buttonLeds;
ButtonBlinkPattern buttonBlink(500, 500);
AudioState audioState;
ControlState controlState;
SerialStopMonitor stopMonitor;
}
void setup() {
  Serial.begin(115200);
  delay(200);
  stopMonitor.begin();
  panel.begin();
  buttonLeds.begin();
  const VisualContext context{millis(), audioState, controlState};
  whiteBlink.begin(panel, context);
  buttonBlink.begin(buttonLeds, context);
  panel.showIfDirty();
}
void loop() {
  if (stopMonitor.update()) {
    panel.clear();
    panel.show();
    buttonLeds.clear();
  }
  if (stopMonitor.isStopped()) return;

  const VisualContext context{millis(), audioState, controlState};
  whiteBlink.update(panel, context);
  buttonBlink.update(buttonLeds, context);
  panel.showIfDirty();
}
