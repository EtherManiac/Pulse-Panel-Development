#pragma once

#include <FastLED.h>

#include "led/led_panel.h"

// Standalone authored App 3 thunderstorm. Visual time is measured from the
// soundtrack play request; positive timing compensation advances the visuals.
class ThunderstormEvent final {
 public:
  struct Cue {
    uint16_t timeMs;
    uint16_t durationMs;
    uint16_t afterglowMs;
    uint8_t style;
    uint8_t intensity;
    int8_t centerBar;
  };

  void begin(LedPanel& panel);
  void trigger(uint32_t nowMs, bool audioStarted);
  bool update(LedPanel& panel, uint32_t nowMs, bool audioPlaying);
  void cancel();
  bool active() const { return active_; }
  void retrigger(uint32_t) {}

 private:
  static constexpr uint32_t totalDurationMs = 17450;
  static constexpr int16_t globalTimingOffsetMs = 0;
  static constexpr uint8_t maximumFlashBrightness = 230;

  uint32_t elapsedMs(uint32_t nowMs) const;
  void renderAmbient(LedPanel& panel, uint32_t nowMs, uint32_t elapsed);
  void renderCue(LedPanel& panel, const Cue& cue, uint32_t age);
  void drawGlow(LedPanel& panel, int8_t centerBar, uint8_t centerRow,
                uint8_t radius, const CRGB& color, uint8_t brightness);
  void drawBolt(LedPanel& panel, int8_t centerBar, uint8_t row,
                uint8_t brightness, uint32_t seed);
  void drawSheet(LedPanel& panel, int8_t centerBar, uint8_t row,
                 uint8_t brightness, uint32_t seed);
  static uint32_t hash(uint32_t value);

  uint32_t startedMs_ = 0;
  bool active_ = false;
  bool audioExpected_ = false;
};
