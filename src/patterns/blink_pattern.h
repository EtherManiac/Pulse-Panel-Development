#pragma once
#include "patterns/pattern.h"

// Focused replacement for the old flash-solid-color-list behavior.
class BlinkPattern final : public Pattern {
 public:
  BlinkPattern(CRGB color, uint32_t onTimeMs, uint32_t offTimeMs,
               uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;

 private:
  void render(LedPanel& panel);
  CRGB color_;
  uint32_t onTimeMs_;
  uint32_t offTimeMs_;
  uint32_t lastTransitionMs_ = 0;
  bool isOn_ = false;
  uint8_t barMask_;
};
