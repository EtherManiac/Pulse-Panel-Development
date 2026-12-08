#include <Arduino.h>
#include "audio/audio_player.h"
#include "button_leds/button_led_bank.h"
#include "controls/button_inputs.h"
#include "runtime/serial_stop_monitor.h"

namespace {
AudioPlayer audio;
ButtonInputs buttons;
ButtonLedBank buttonLeds;
SerialStopMonitor stopMonitor;

constexpr ControlButton allButtons[] = {
    ControlButton::Event,
    ControlButton::Previous,
    ControlButton::PausePlay,
    ControlButton::Next,
    ControlButton::Mode,
};

const __FlashStringHelper* buttonName(ControlButton button) {
  switch (button) {
    case ControlButton::Event: return F("Event");
    case ControlButton::Previous: return F("Previous");
    case ControlButton::PausePlay: return F("Pause/play");
    case ControlButton::Next: return F("Next");
    case ControlButton::Mode: return F("Mode");
  }
  return F("Unknown");
}

ButtonLed correspondingLed(ControlButton button) {
  switch (button) {
    case ControlButton::Event: return ButtonLed::Event;
    case ControlButton::Previous: return ButtonLed::Previous;
    case ControlButton::PausePlay: return ButtonLed::PausePlay;
    case ControlButton::Next: return ButtonLed::Next;
    case ControlButton::Mode: return ButtonLed::Mode;
  }
  return ButtonLed::Event;
}

void applyState(ControlButton button) {
  buttonLeds.set(correspondingLed(button), !buttons.pressed(button));
}

void printState(ControlButton button) {
  Serial.print(buttonName(button));
  Serial.print(F(": "));
  Serial.println(buttons.pressed(button) ? F("PRESSED") : F("released"));
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  stopMonitor.begin();
  buttonLeds.begin();

  const bool codecReady = audio.begin(false);
  if (!codecReady) {
    Serial.println(F("Mode button unavailable because VS1053 initialization failed."));
  }
  buttons.begin(audio);

  Serial.println(F("Button input test ready. Current states:"));
  for (ControlButton button : allButtons) {
    printState(button);
    applyState(button);
  }
  Serial.println(F("State changes will be printed after 30 ms debounce."));
}

void loop() {
  if (stopMonitor.update()) buttonLeds.clear();
  if (stopMonitor.isStopped()) return;

  buttons.update(millis());
  for (ControlButton button : allButtons) {
    if (buttons.changed(button)) {
      printState(button);
      applyState(button);
    }
  }
}
