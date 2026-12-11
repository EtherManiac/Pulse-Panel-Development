#pragma once
#include <FastLED.h>
#include "config/led_config.h"

class LedPanel {
 public:
  void begin(uint8_t brightness = LedConfig::defaultBrightness);
  void setBrightness(uint8_t brightness);
  void clear();
  void show();
  void showIfDirty();
  void setPhysicalLed(uint16_t index, const CRGB& color);
  CRGB physicalLed(uint16_t index) const;
  void setBarPixel(uint8_t bar, uint16_t position, const CRGB& color);
  CRGB barPixel(uint8_t bar, uint16_t position) const;
  void blendBarPixelByMaximum(uint8_t bar, uint16_t position, const CRGB& color);
  void fillBar(uint8_t bar, const CRGB& color);
  // A bar overlay changes only the displayed frame. The playlist framebuffer
  // remains intact, so removing an overlay immediately reveals the pattern.
  void setBarOverlay(uint8_t bar, bool enabled, const CRGB& color = CRGB::Black);
  void clearBarOverlays();
  // Optional logical 5 x 60 view; bar-oriented patterns can ignore it.
  void setPixel(uint8_t x, uint16_t y, const CRGB& color);

 private:
  uint16_t physicalIndex(uint8_t bar, uint16_t position) const;
  CRGB pixels_[LedConfig::ledCount];
  CRGB outputPixels_[LedConfig::ledCount];
  CRGB barOverlayColors_[LedConfig::barCount];
  uint8_t barOverlayMask_ = 0;
  bool dirty_ = false;
};
