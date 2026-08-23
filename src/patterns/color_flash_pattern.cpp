#include "patterns/color_flash_pattern.h"

ColorFlashPattern::ColorFlashPattern(CRGB* colors, uint8_t colorCount,
                                     uint32_t halfCycleMs, bool randomize,
                                     uint8_t barMask)
    : colors_(colors), colorCount_(colorCount), halfCycleMs_(halfCycleMs),
      randomize_(randomize), barMask_(barMask) {}
void ColorFlashPattern::begin(LedPanel& panel, const VisualContext& context) {
  colorIndex_ = 0;
  if (randomize_) shuffleColors();
  isOn_ = true;
  lastTransitionMs_ = context.nowMs;
  render(panel);
}
bool ColorFlashPattern::update(LedPanel& panel, const VisualContext& context) {
  if (context.nowMs - lastTransitionMs_ < halfCycleMs_) return false;
  lastTransitionMs_ = context.nowMs;
  isOn_ = !isOn_;
  if (isOn_ && colorCount_ > 0) {
    ++colorIndex_;
    if (colorIndex_ >= colorCount_) {
      if (randomize_) shuffleColors();
      colorIndex_ = 0;
    }
  }
  render(panel);
  return !isOn_;
}
void ColorFlashPattern::render(LedPanel& panel) {
  const CRGB color = (isOn_ && colorCount_ > 0) ? colors_[colorIndex_] : CRGB::Black;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (barMask_ & (1U << bar)) panel.fillBar(bar, color);
  }
}

void ColorFlashPattern::shuffleColors() {
  for (int16_t i = static_cast<int16_t>(colorCount_) - 1; i > 0; --i) {
    const uint8_t swapWith = random(i + 1);
    const CRGB temporary = colors_[i];
    colors_[i] = colors_[swapWith];
    colors_[swapWith] = temporary;
  }
}
