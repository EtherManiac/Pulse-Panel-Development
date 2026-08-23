#include "patterns/solid_color_pattern.h"

SolidColorPattern::SolidColorPattern(CRGB color, uint8_t barMask)
    : color_(color), barMask_(barMask) {}
void SolidColorPattern::begin(LedPanel& panel, const VisualContext&) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (barMask_ & (1U << bar)) panel.fillBar(bar, color_);
  }
}
bool SolidColorPattern::update(LedPanel&, const VisualContext&) { return true; }
