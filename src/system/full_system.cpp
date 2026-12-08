#include "system/full_system.h"

#include <Arduino.h>

#include "config/pin_config.h"

FullSystem::FullSystem()
    : appManager_(audio_, panel_, buttonLeds_, buttons_, controls_, audioState_,
                  controlState_) {}

void FullSystem::begin() {
  Serial.begin(115200);
  panel_.begin();
  buttonLeds_.begin();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  const bool audioReady = audio_.begin();
  Serial.println(audioReady ? F("Audio hardware ready")
                            : F("Audio hardware unavailable"));
  appManager_.begin();
}

void FullSystem::update() { appManager_.update(millis()); }

void FullSystem::stop() { appManager_.stop(); }
