#pragma once

#include "patterns/pattern.h"

// A single evolution of the original moving/alternating/solid demo. Each bar
// independently chooses a solid or multicolored style, then styles can be
// reassigned or swapped while the pattern runs.
class LegacyBarMixPattern final : public Pattern {
 public:
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;

 private:
  struct BarStyle {
    CRGB colors[3] = {CRGB::Black, CRGB::Black, CRGB::Black};
    uint8_t colorCount = 1;
    uint8_t phase = 0;
    bool solid = true;
    uint32_t nextChangeMs = 0;
    uint32_t dotStartedMs = 0;
    uint32_t dotTravelMs = 1200;
  };

  void assignBar(uint8_t bar, uint32_t nowMs);
  void renderBar(LedPanel& panel, uint8_t bar);
  void renderDotBar(LedPanel& panel, uint8_t bar, uint32_t nowMs);
  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  CRGB randomColor();

  BarStyle bars_[LedConfig::barCount];
  uint32_t randomState_ = 1;
  uint32_t nextJumpMs_ = 0;
  bool legacyDotsMode_ = false;
};
