#pragma once
#include "patterns/pattern.h"

class SolidColorPattern final : public Pattern {
 public:
  SolidColorPattern(CRGB color, uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
 private:
  CRGB color_;
  uint8_t barMask_;
};
