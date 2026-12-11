#pragma once

#include <FastLED.h>

#include "led/led_panel.h"

// Standalone Event Mode fireworks show. The main show is synchronized to the
// premixed 9005.mp3 track. Repeated Event presses create silent visual-only
// overlay fireworks without restarting the main show or audio.
class FireworksEvent final {
 public:
  void begin(LedPanel& panel);
  bool update(LedPanel& panel, uint32_t nowMs, bool audioPlaying);
  void trigger(uint32_t nowMs, bool audioStarted);
  bool spawnOverlay(uint32_t nowMs);
  void cancel();
  bool active() const;

 private:
  static constexpr uint8_t maximumMainBursts = 11;
  static constexpr uint8_t maximumOverlays = 5;

  struct Burst {
    uint16_t launchMs;
    uint16_t burstMs;
    uint16_t crackleMs;
    float x;
    float y;
    uint8_t palette;
    uint8_t particleCount;
    uint8_t radius;
  };

  struct Overlay {
    bool active = false;
    uint32_t launchMs = 0;
    uint16_t flightMs = 300;
    float x = 0.0f;
    float y = 0.0f;
    uint8_t palette = 0;
    uint8_t particleCount = 16;
    uint8_t radius = 7;
    bool crackle = false;
    uint32_t seed = 1;
  };

  void renderMain(LedPanel& panel, uint32_t showTimeMs);
  void renderOverlay(LedPanel& panel, const Overlay& overlay,
                     uint32_t nowMs);
  void renderRocket(LedPanel& panel, const Burst& burst, uint32_t showTimeMs);
  void renderBurst(LedPanel& panel, float x, float y, uint8_t palette,
                   uint8_t particleCount, uint8_t radius, bool crackle,
                   uint16_t crackleDelayMs, uint32_t ageMs, uint32_t seed);
  void drawPoint(LedPanel& panel, float x, float y, const CRGB& color,
                 uint8_t radius);
  void drawRocketTrail(LedPanel& panel, float x, float y, float progress,
                       const CRGB& color);
  CRGB paletteColor(uint8_t palette, uint8_t particle, uint8_t brightness) const;
  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  uint32_t elapsedShowTime(uint32_t nowMs) const;

  static constexpr uint32_t totalDurationMs = 10554;
  // Positive compensation advances visuals relative to audio startup.
  static constexpr int16_t globalAudioStartupCompensationMs = 0;
  static constexpr int16_t launchLeadTimeMs = 0;
  static constexpr int16_t explosionCueOffsetMs = 0;

  static const Burst mainBursts_[maximumMainBursts];
  Overlay overlays_[maximumOverlays];
  uint32_t startedMs_ = 0;
  uint32_t randomState_ = 1;
  bool active_ = false;
  bool audioExpected_ = false;
};
