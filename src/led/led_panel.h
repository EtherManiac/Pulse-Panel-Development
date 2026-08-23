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
  void setBarPixel(uint8_t bar, uint16_t position, const CRGB& color);
  void blendBarPixelByMaximum(uint8_t bar, uint16_t position, const CRGB& color);
  void fillBar(uint8_t bar, const CRGB& color);
  // Optional logical 5 x 60 view; bar-oriented patterns can ignore it.
  void setPixel(uint8_t x, uint16_t y, const CRGB& color);

 private:
  uint16_t physicalIndex(uint8_t bar, uint16_t position) const;
  CRGB pixels_[LedConfig::ledCount];
  bool dirty_ = false;
};
