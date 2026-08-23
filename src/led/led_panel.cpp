#include "led/led_panel.h"
#include "config/pin_config.h"

void LedPanel::begin(uint8_t brightness) {
  FastLED.addLeds<WS2812B, Pins::ledData, GRB>(pixels_, LedConfig::ledCount);
  FastLED.setBrightness(brightness);
  FastLED.clear(true);
  dirty_ = false;
}
void LedPanel::setBrightness(uint8_t brightness) { FastLED.setBrightness(brightness); }
void LedPanel::clear() {
  fill_solid(pixels_, LedConfig::ledCount, CRGB::Black);
  dirty_ = true;
}
void LedPanel::show() {
  FastLED.show();
  dirty_ = false;
}
void LedPanel::showIfDirty() {
  if (dirty_) show();
}
void LedPanel::setPhysicalLed(uint16_t index, const CRGB& color) {
  if (index < LedConfig::ledCount) {
    pixels_[index] = color;
    dirty_ = true;
  }
}
uint16_t LedPanel::physicalIndex(uint8_t bar, uint16_t position) const {
  const uint16_t mapped = LedConfig::reversedBars[bar]
      ? LedConfig::ledsPerBar - 1 - position : position;
  return static_cast<uint16_t>(bar) * LedConfig::ledsPerBar + mapped;
}
void LedPanel::setBarPixel(uint8_t bar, uint16_t position, const CRGB& color) {
  if (bar >= LedConfig::barCount || position >= LedConfig::ledsPerBar) return;
  pixels_[physicalIndex(bar, position)] = color;
  dirty_ = true;
}
void LedPanel::blendBarPixelByMaximum(uint8_t bar, uint16_t position,
                                      const CRGB& color) {
  if (bar >= LedConfig::barCount || position >= LedConfig::ledsPerBar) return;
  CRGB& existing = pixels_[physicalIndex(bar, position)];
  existing.r = max(existing.r, color.r);
  existing.g = max(existing.g, color.g);
  existing.b = max(existing.b, color.b);
  dirty_ = true;
}
void LedPanel::fillBar(uint8_t bar, const CRGB& color) {
  if (bar >= LedConfig::barCount) return;
  for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
    setBarPixel(bar, position, color);
  }
}
void LedPanel::setPixel(uint8_t x, uint16_t y, const CRGB& color) {
  setBarPixel(x, y, color);
}
