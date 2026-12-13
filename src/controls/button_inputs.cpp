#include "controls/button_inputs.h"
#include "config/pin_config.h"

bool ButtonInputs::begin(AudioPlayer& audio) {
  audio_ = &audio;
  for (uint8_t index = 0; index < 4; ++index) {
    pinMode(Pins::arduinoButtons[index], INPUT_PULLUP);
  }
  modeAvailable_ = audio_->configureGpioInput(Pins::musicMakerModeButton);

  const uint32_t nowMs = millis();
  for (uint8_t index = 0; index < buttonCount; ++index) {
    rawStates_[index] = readRaw(index);
    stableStates_[index] = rawStates_[index];
    changedStates_[index] = false;
    rawChangedMs_[index] = nowMs;
    changedAtMs_[index] = nowMs;
    rawChangedUs_[index] = micros();
    debouncedAtUs_[index] = rawChangedUs_[index];
  }
  return modeAvailable_;
}

void ButtonInputs::update(uint32_t nowMs) {
  for (uint8_t index = 0; index < buttonCount; ++index) {
    changedStates_[index] = false;
    if (index == static_cast<uint8_t>(ControlButton::Mode) && !modeAvailable_) continue;

    const bool raw = readRaw(index);
    if (raw != rawStates_[index]) {
      rawStates_[index] = raw;
      rawChangedMs_[index] = nowMs;
      rawChangedUs_[index] = micros();
    }
    if (raw != stableStates_[index] && nowMs - rawChangedMs_[index] >= debounceMs) {
      stableStates_[index] = raw;
      changedStates_[index] = true;
      changedAtMs_[index] = rawChangedMs_[index];
      debouncedAtUs_[index] = micros();
    }
  }
}

bool ButtonInputs::pressed(ControlButton button) const {
  return stableStates_[static_cast<uint8_t>(button)];
}

bool ButtonInputs::changed(ControlButton button) const {
  return changedStates_[static_cast<uint8_t>(button)];
}

uint32_t ButtonInputs::changedAt(ControlButton button) const {
  return changedAtMs_[static_cast<uint8_t>(button)];
}

uint32_t ButtonInputs::changedAtMicros(ControlButton button) const {
  return rawChangedUs_[static_cast<uint8_t>(button)];
}

uint32_t ButtonInputs::debouncedAtMicros(ControlButton button) const {
  return debouncedAtUs_[static_cast<uint8_t>(button)];
}

bool ButtonInputs::modeInputAvailable() const { return modeAvailable_; }

bool ButtonInputs::readRaw(uint8_t index) const {
  if (index < 4) {
    // Arduino buttons connect to ground and are active low.
    return digitalRead(Pins::arduinoButtons[index]) == LOW;
  }
  if (!modeAvailable_) return false;
  bool high = false;
  // The shield has a pull-down; the Mode button connects GPIO4 to shield 3V.
  return audio_->readGpio(Pins::musicMakerModeButton, high) && high;
}
