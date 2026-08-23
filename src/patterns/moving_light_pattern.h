#pragma once
#include "patterns/pattern.h"

class MovingLightPattern final : public Pattern {
 public:
  MovingLightPattern(CRGB color, uint32_t travelTimeMs, uint32_t spawnIntervalMs,
                     uint8_t trailLength, uint8_t maximumHeads,
                     uint8_t maximumBrightness, bool reverse, bool oneShot,
                     uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
 private:
  static constexpr uint8_t maxStoredHeads = 4;
  struct BarState {
    uint32_t spawnedAt[maxStoredHeads] = {0, 0, 0, 0};
    uint32_t lastSpawnMs = 0;
    uint8_t totalHeadsSpawned = 0;
  };
  bool renderBar(LedPanel& panel, uint8_t bar, uint32_t nowMs);
  CRGB color_;
  uint32_t travelTimeMs_;
  uint32_t spawnIntervalMs_;
  uint8_t trailLength_;
  uint8_t maximumHeads_;
  uint8_t maximumBrightness_;
  bool reverse_;
  bool oneShot_;
  uint8_t barMask_;
  BarState states_[LedConfig::barCount];
};
