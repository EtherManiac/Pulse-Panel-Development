#pragma once
#include "patterns/pattern.h"

class AlternatingColorsPattern final : public Pattern {
 public:
  AlternatingColorsPattern(CRGB first, CRGB second, uint32_t halfCycleMs,
                           uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
 private:
  void render(LedPanel& panel);
  CRGB first_;
  CRGB second_;
  uint32_t halfCycleMs_;
  uint8_t barMask_;
  uint32_t lastTransitionMs_ = 0;
  bool flipped_ = false;
};
