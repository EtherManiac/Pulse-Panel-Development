#include <Arduino.h>

#include "audio/audio_player.h"
#include "audio/shuffled_track_player.h"
#include "button_leds/button_led_bank.h"
#include "config/audio_config.h"
#include "config/pin_config.h"
#include "controls/button_inputs.h"
#include "led/led_panel.h"
#include "apps/pattern_preview/new_music_patterns.h"
#include "types/audio_state.h"
#include "types/control_state.h"
#include "types/visual_context.h"

namespace {
constexpr uint8_t defaultPatternIndex = 0;
constexpr uint8_t catalogueNumbers[] = {
    21, 22, 23, 24, 25, 26, 28,
    5,  6,  7,  8,  9,  10, 11,
    13, 15, 16, 17, 19, 20,
};
constexpr uint8_t previewCount = sizeof(catalogueNumbers) / sizeof(catalogueNumbers[0]);

AudioPlayer audio;
ShuffledTrackPlayer music;
ButtonInputs buttons;
ButtonLedBank buttonLeds;
LedPanel panel;
AudioState audioState;
ControlState controlState;

NewMusicPattern pattern;

ButtonLed ledForButton(ControlButton button) {
  switch (button) {
    case ControlButton::Event: return ButtonLed::Event;
    case ControlButton::Previous: return ButtonLed::Previous;
    case ControlButton::PausePlay: return ButtonLed::PausePlay;
    case ControlButton::Next: return ButtonLed::Next;
    case ControlButton::Mode: return ButtonLed::Mode;
  }
  return ButtonLed::Event;
}

void updateButtonLeds() {
  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    const ControlButton button = static_cast<ControlButton>(index);
    buttonLeds.set(ledForButton(button), !buttons.pressed(button));
  }
}

void selectPattern(uint8_t index, uint32_t nowMs) {
  const uint8_t selected = index % previewCount;
  pattern.setPattern(static_cast<NewMusicPatternId>(selected));
  const VisualContext context{nowMs, audioState, controlState};
  panel.clear();
  pattern.begin(panel, context);
  panel.showIfDirty();
  const uint8_t catalogueNumber = catalogueNumbers[selected];
  Serial.print(F("Visual currently showing: "));
  Serial.print(catalogueNumber);
  Serial.print(F(" - "));
  Serial.println(newMusicPatternName(static_cast<NewMusicPatternId>(selected)));
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  panel.begin();
  buttonLeds.begin();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  const bool audioReady = audio.begin();
  Serial.println(audioReady ? F("Audio hardware ready")
                            : F("Audio hardware unavailable"));
  buttons.begin(audio);
  if (audioReady) {
    music.begin(audio, AudioConfig::trackCount);
  }

  Serial.println(F("Pattern preview app started."));
  Serial.println(F("Next = next new pattern; Event = restart pattern."));
  Serial.println(F("Previous/Pause/Play control music."));
  selectPattern(defaultPatternIndex, millis());
  updateButtonLeds();
}

void loop() {
  const uint32_t nowMs = millis();
  buttons.update(nowMs);
  updateButtonLeds();

  if (buttons.changed(ControlButton::Event) &&
      buttons.pressed(ControlButton::Event)) {
    selectPattern(static_cast<uint8_t>(pattern.id()), nowMs);
  }
  if (buttons.changed(ControlButton::Previous) &&
      buttons.pressed(ControlButton::Previous)) {
    music.previous();
  }
  if (buttons.changed(ControlButton::PausePlay) &&
      buttons.pressed(ControlButton::PausePlay)) {
    music.togglePause();
  }
  if (buttons.changed(ControlButton::Next) &&
      buttons.pressed(ControlButton::Next)) {
    selectPattern(static_cast<uint8_t>(pattern.id()) + 1, nowMs);
  }

  audio.update();
  music.update();
  const int centeredAudio = abs(analogRead(Pins::audioAnalysisInput) - 512);
  audioState.level = audioState.level * 0.88f +
                     (static_cast<float>(centeredAudio) / 512.0f) * 0.12f;
  audioState.trackPlaying = audio.isPlaying();

  const VisualContext context{nowMs, audioState, controlState};
  pattern.update(panel, context);
  panel.showIfDirty();
}
