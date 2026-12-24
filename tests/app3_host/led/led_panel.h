#pragma once

#include <assert.h>
#include <stdint.h>
#include <string.h>

// Logical RGB only. The desktop fixtures precede wiring and panel brightness.
namespace LedConfig {
constexpr int barCount = 5;
constexpr int ledsPerBar = 60;
}

struct CRGB {
  uint8_t r, g, b;
  CRGB(uint8_t r = 0, uint8_t g = 0, uint8_t b = 0) : r(r), g(g), b(b) {}
};

struct LedPanel {
  CRGB pixels[LedConfig::barCount][LedConfig::ledsPerBar];
  void setBarPixel(uint8_t lane, uint16_t y, CRGB color) {
    assert(lane < LedConfig::barCount && y < LedConfig::ledsPerBar);
    pixels[lane][y] = color;
  }
  void clear() { memset(pixels, 0, sizeof pixels); }
  bool dark() const {
    for (const auto& bar : pixels)
      for (const auto& p : bar)
        if (p.r || p.g || p.b) return false;
    return true;
  }
};
