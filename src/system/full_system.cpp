#include "system/full_system.h"
#include <Arduino.h>
#include "config/audio_config.h"
#include "config/pin_config.h"
#include "playlists/legacy_demo_playlist.h"

void FullSystem::begin() {
  Serial.begin(115200);
  controls_.begin();
  panel_.begin();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());
  const bool audioReady = audio_.begin();
  Serial.println(audioReady ? F("Audio hardware ready") : F("Audio hardware unavailable"));
  if (audioReady && !shuffledTracks_.begin(audio_, AudioConfig::trackCount)) {
    Serial.println(F("No shuffled audio track could be started"));
  }
  const VisualContext context{millis(), audioState_, controls_.state()};
  visuals_.begin(legacyDemoPlaylist(), panel_, context);
}
void FullSystem::update() {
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
  panel_.show();
}
