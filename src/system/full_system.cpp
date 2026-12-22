#include "system/full_system.h"

#include <Arduino.h>

#include "config/audio_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"

FullSystem::FullSystem()
    : appManager_(audio_, panel_, buttonLeds_, buttons_, controls_, audioState_,
                  controlState_) {}

void FullSystem::begin() {
  Serial.begin(115200);
  panel_.begin();
  buttonLeds_.begin();
  // Do not claim the framework ADC before Playlist installs its independent
  // timer-paced scan controller. A startup entropy sample is not worth
  // creating an ADC ownership conflict; micros() is sufficient for the
  // existing visual randomization.
  randomSeed(micros());

  const bool audioReady = audio_.begin();
  Serial.println(audioReady ? F("Audio hardware ready")
                            : F("Audio hardware unavailable"));
  appManager_.begin();
  updateVolumeFromSlider();
}

void FullSystem::update() {
  if (!appManager_.diagnosticVolumeOverrideActive()) updateVolumeFromSlider();
  appManager_.update(millis());
  if (!appManager_.diagnosticVolumeOverrideActive()) {
    // The diagnostic test temporarily writes codec attenuation after the
    // normal slider update. Reapply the physical slider once that override
    // ends, even if the knob itself never moved.
    updateVolumeFromSlider();
  }
}

void FullSystem::updateVolumeFromSlider() {
  uint16_t reading = 0;
  auto& meter = audioMeterPattern();
  if (meter.acquisitionActive()) {
    // Both music modes scan A1 alongside A0/A2. Wait for the first scan.
    if (!meter.volumeSliderReading(reading)) return;
  } else {
    // Avoid opening the framework ADC in the gap between music modes.
    if (appManager_.waitingForMusicStart()) return;
    reading = static_cast<uint16_t>(analogRead(Pins::volumeSlider));
  }
  reading = constrain(reading, 0, AudioConfig::volumeSliderAdcMax);
  const uint8_t attenuation = static_cast<uint8_t>(map(
      reading, 0, AudioConfig::volumeSliderAdcMax,
      AudioConfig::volumeSliderMinAttenuation,
      AudioConfig::volumeSliderMaxAttenuation));

  if (attenuation == lastSliderAttenuation_) return;

  lastSliderAttenuation_ = attenuation;
  audioState_.appliedAttenuation = attenuation;
  audio_.setVolume(attenuation, attenuation);
}

void FullSystem::stop() { appManager_.stop(); }

void FullSystem::setGuitarHeroDevelopmentMode(bool enabled) {
  appManager_.setGuitarHeroDevelopmentMode(enabled);
}

void FullSystem::handleA0DiagnosticsCommand(A0DiagnosticsCommand command) {
  appManager_.handleA0DiagnosticsCommand(command);
}
