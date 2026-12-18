#pragma once

#include <FastLED.h>

#include "led/led_panel.h"

namespace ThunderstormConfig {
constexpr uint8_t maximumFlashBrightness = 230;
// Positive offsets advance visuals. The existing playback correction applies
// once to event time. Fine tuning shifts only the four lightning overlays.
constexpr int16_t globalTimingOffsetMs = 0;
constexpr int16_t lightningTimingOffsetMs = 0;
}  // namespace ThunderstormConfig

class ThunderstormEvent final {
 public:
  void begin(LedPanel& panel);
  void trigger(uint32_t nowMs, bool audioStarted);
  bool update(LedPanel& panel, uint32_t nowMs, bool audioPlaying);
  void cancel();
  bool active() const { return active_; }
  void retrigger(uint32_t) {}

 private:
  static constexpr uint32_t totalDurationMs = 17450;
  uint32_t elapsedMs(uint32_t nowMs) const;
  void renderAmbient(LedPanel& panel, uint32_t nowMs, uint32_t elapsed);
  static uint32_t hash(uint32_t value);

  uint32_t startedMs_ = 0;
  bool active_ = false;
  bool audioExpected_ = false;
};
