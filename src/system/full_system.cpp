#include "system/full_system.h"

#include <Arduino.h>

#include "config/audio_config.h"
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
  updateVolumeFromSlider();
  appManager_.begin();
}

void FullSystem::update() {
  updateVolumeFromSlider();
  appManager_.update(millis());
}

void FullSystem::updateVolumeFromSlider() {
  const uint16_t reading =
      constrain(analogRead(Pins::volumeSlider), 0,
                AudioConfig::volumeSliderAdcMax);
  const uint8_t attenuation = static_cast<uint8_t>(map(
      reading, 0, AudioConfig::volumeSliderAdcMax,
      AudioConfig::volumeSliderMinAttenuation,
      AudioConfig::volumeSliderMaxAttenuation));

  if (attenuation == lastSliderAttenuation_) return;

  lastSliderAttenuation_ = attenuation;
  audio_.setVolume(attenuation, attenuation);
}

void FullSystem::stop() { appManager_.stop(); }

void FullSystem::setGuitarHeroDevelopmentMode(bool enabled) {
  appManager_.setGuitarHeroDevelopmentMode(enabled);
}
