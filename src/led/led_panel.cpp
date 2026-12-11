#include "led/led_panel.h"
#include "config/pin_config.h"

void LedPanel::begin(uint8_t brightness) {
  FastLED.addLeds<WS2812B, Pins::ledData, GRB>(outputPixels_, LedConfig::ledCount);
  FastLED.setBrightness(brightness);
  fill_solid(pixels_, LedConfig::ledCount, CRGB::Black);
  fill_solid(eventPixels_, LedConfig::ledCount, CRGB::Black);
  fill_solid(outputPixels_, LedConfig::ledCount, CRGB::Black);
  memset(eventOwned_, 0, sizeof(eventOwned_));
  FastLED.clear(true);
  barOverlayMask_ = 0;
  dirty_ = false;
}
void LedPanel::setBrightness(uint8_t brightness) { FastLED.setBrightness(brightness); }
void LedPanel::clear() {
  fill_solid(pixels_, LedConfig::ledCount, CRGB::Black);
  dirty_ = true;
}
void LedPanel::show() {
  // Compose transient overlays into the hardware output buffer without
  // overwriting the playlist's underlying frame.
  for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
    outputPixels_[index] = pixels_[index];
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barOverlayMask_ & (1U << bar))) continue;
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      outputPixels_[physicalIndex(bar, position)] = barOverlayColors_[bar];
    }
  }
  FastLED.show();
  dirty_ = false;
}
void LedPanel::beginEventFrame() {
  memset(eventOwned_, 0, sizeof(eventOwned_));
  dirty_ = true;
}
void LedPanel::claimEventPhysical(uint16_t index, const CRGB& color) {
  if (index >= LedConfig::ledCount) return;
  eventOwned_[index] = true;
  eventPixels_[index] = color;
  dirty_ = true;
}
void LedPanel::claimEventBarPixel(uint8_t bar, uint16_t position,
                                  const CRGB& color) {
  if (bar >= LedConfig::barCount || position >= LedConfig::ledsPerBar) return;
  claimEventPhysical(physicalIndex(bar, position), color);
}
void LedPanel::claimEventAll(const CRGB& color) {
  for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
    eventOwned_[index] = true;
    eventPixels_[index] = color;
  }
  dirty_ = true;
}
void LedPanel::showComposed() {
  for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
    outputPixels_[index] = eventOwned_[index] ? eventPixels_[index]
                                              : pixels_[index];
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barOverlayMask_ & (1U << bar))) continue;
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const uint16_t index = physicalIndex(bar, position);
      if (!eventOwned_[index]) outputPixels_[index] = barOverlayColors_[bar];
    }
  }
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
CRGB LedPanel::physicalLed(uint16_t index) const {
  return index < LedConfig::ledCount ? pixels_[index] : CRGB::Black;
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
CRGB LedPanel::barPixel(uint8_t bar, uint16_t position) const {
  if (bar >= LedConfig::barCount || position >= LedConfig::ledsPerBar) {
    return CRGB::Black;
  }
  return pixels_[physicalIndex(bar, position)];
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
void LedPanel::setBarOverlay(uint8_t bar, bool enabled, const CRGB& color) {
  if (bar >= LedConfig::barCount) return;
  const uint8_t bit = 1U << bar;
  if (enabled) {
    barOverlayMask_ |= bit;
    barOverlayColors_[bar] = color;
  } else {
    barOverlayMask_ &= ~bit;
  }
  dirty_ = true;
}
void LedPanel::clearBarOverlays() {
  if (barOverlayMask_ == 0) return;
  barOverlayMask_ = 0;
  dirty_ = true;
}
void LedPanel::setPixel(uint8_t x, uint16_t y, const CRGB& color) {
  setBarPixel(x, y, color);
}
