#pragma once
#include <Arduino.h>
#include "audio/audio_player.h"

enum class ControlButton : uint8_t {
  Event = 0,
  Previous,
  PausePlay,
  Next,
  Mode,
};

// Debounced, non-blocking input facade for four Arduino buttons and the Mode
// button exposed through VS1053 GPIO4.
class ButtonInputs {
 public:
  static constexpr uint8_t buttonCount = 5;

  bool begin(AudioPlayer& audio);
  void update(uint32_t nowMs);
  bool pressed(ControlButton button) const;
  bool changed(ControlButton button) const;
  // Timestamp of the raw edge that remained stable through debounce and was
  // therefore accepted as a changed input. Valid when changed(button) is true.
  uint32_t changedAt(ControlButton button) const;
  // High-resolution diagnostic timestamps. changedAt() remains the timestamp
  // used by the existing Guitar Hero judgment path.
  uint32_t changedAtMicros(ControlButton button) const;
  uint32_t debouncedAtMicros(ControlButton button) const;
  bool modeInputAvailable() const;

 private:
  static constexpr uint16_t debounceMs = 30;
  bool readRaw(uint8_t index) const;

  AudioPlayer* audio_ = nullptr;
  bool rawStates_[buttonCount] = {};
  bool stableStates_[buttonCount] = {};
  bool changedStates_[buttonCount] = {};
  uint32_t rawChangedMs_[buttonCount] = {};
  uint32_t changedAtMs_[buttonCount] = {};
  uint32_t rawChangedUs_[buttonCount] = {};
  uint32_t debouncedAtUs_[buttonCount] = {};
  bool modeAvailable_ = false;
};
