#include "system/full_system.h"
#include <Arduino.h>
#include "config/audio_config.h"
#include "config/pin_config.h"
#include "playlists/legacy_demo_playlist.h"

namespace {
constexpr ControlButton allButtons[] = {
    ControlButton::Event,
    ControlButton::Previous,
    ControlButton::PausePlay,
    ControlButton::Next,
    ControlButton::Mode,
};

constexpr CRGB buttonBarColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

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
}  // namespace

void FullSystem::begin() {
  Serial.begin(115200);
  controls_.begin();
  panel_.begin();
  buttonLeds_.begin();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());
  const bool audioReady = audio_.begin();
  Serial.println(audioReady ? F("Audio hardware ready") : F("Audio hardware unavailable"));
  buttons_.begin(audio_);
  for (ControlButton button : allButtons) {
    buttonLeds_.set(correspondingLed(button), buttons_.pressed(button));
    const uint8_t index = static_cast<uint8_t>(button);
    panel_.setBarOverlay(index, buttons_.pressed(button), buttonBarColors[index]);
  }
  if (audioReady && !shuffledTracks_.begin(audio_, AudioConfig::trackCount)) {
    Serial.println(F("No shuffled audio track could be started"));
  }
  const VisualContext context{millis(), audioState_, controls_.state()};
  visuals_.begin(legacyDemoPlaylist(), panel_, context);
}
void FullSystem::update() {
  buttons_.update(millis());
  for (ControlButton button : allButtons) {
    if (buttons_.changed(button)) {
      buttonLeds_.set(correspondingLed(button), buttons_.pressed(button));
      const uint8_t index = static_cast<uint8_t>(button);
      panel_.setBarOverlay(index, buttons_.pressed(button), buttonBarColors[index]);
    }
  }
  controls_.update();
  audio_.update();
  shuffledTracks_.update();
  audioState_.trackPlaying = audio_.isPlaying();
  const VisualContext context{millis(), audioState_, controls_.state()};
  visuals_.update(panel_, context);
}

void FullSystem::stop() {
  audio_.stop();
  audioState_.trackPlaying = false;
  panel_.clear();
  panel_.clearBarOverlays();
  panel_.show();
  buttonLeds_.clear();
}
