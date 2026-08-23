#pragma once
#include "patterns/pattern.h"

// Flashes colors with a black phase between them. This preserves the old
// FLASH_SOLID_COLOR_LIST behavior without modifying the caller's color list.
class ColorFlashPattern final : public Pattern {
 public:
  ColorFlashPattern(CRGB* colors, uint8_t colorCount, uint32_t halfCycleMs,
                    bool randomize, uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
 private:
  void shuffleColors();
  void render(LedPanel& panel);
  CRGB* colors_;
  uint8_t colorCount_;
  uint32_t halfCycleMs_;
  bool randomize_;
  uint8_t barMask_;
  uint8_t colorIndex_ = 0;
  uint32_t lastTransitionMs_ = 0;
  bool isOn_ = false;
};
