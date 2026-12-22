#include "system/boot_sequence.h"

#include <math.h>

namespace BootSequence {
namespace {
static_assert(LedConfig::barCount == 5 && LedConfig::ledsPerBar == 60,
              "Pulse Ignition is authored for the five 60-pixel bars");
constexpr CRGB waveColors[] = {
    {22, 135, 255}, {25, 220, 235}, {160, 80, 255},
    {255, 80, 130}, {255, 180, 60}};

float band(float delta, float width) {
  const float z = delta / width;
  // Contributions beyond five standard deviations round to less than one count.
  return fabsf(z) < 5.0f ? expf(-0.5f * z * z) : 0.0f;
}

uint8_t channel(float sum, float fade = 1.0f) {
  return static_cast<uint8_t>(fminf(sum, 255.0f) * fade + 0.5f);
}

void drawPair(LedPanel& panel, uint8_t bar, uint8_t y, CRGB color) {
  panel.setBarPixel(bar, 30 - y, color);
  if (y > 0 && y < 30) panel.setBarPixel(bar, 30 + y, color);
}
}  // namespace

void drawFrame(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs >= animationMs) {
    panel.clear();
    return;
  }
  const bool expanding = elapsedMs >= impactMs;
  const float p = float(elapsedMs) / impactMs;
  const float u = expanding ? (elapsedMs - impactMs) * 0.001f : 0.0f;
  const float flash = 0.8f * band(u, 0.10f);
  const float goldGain = expf(-0.65f * u);
  const float waveGain = 0.83f * expf(-0.8f * u);
  const float trailGain = 0.35f * expf(-0.9f * u);
  const float fade = fminf(1.0f, float(animationMs - elapsedMs) / fadeOutMs);

  // Reflect the 93 unique distances across the center. Only the colors
  // of the outgoing waves differ between the left and right bars.
  for (uint8_t x = 0; x <= 2; ++x) {
    const int dx = 14 * x;
    for (uint8_t y = 0; y <= 30; ++y) {
      const float d = sqrtf(float(dx * dx + y * y));
      if (!expanding) {
        const float ring = band(d - (34 * (1 - p) + 2), 2.6f) * (0.3f + 0.65f * p);
        const float core = band(d, 3 + 7 * p) * p * 0.8f;
        const float inner = band(d - 26 * (1 - p), 1.3f) * p * 0.8f;
        const CRGB color(channel(255 * (ring + core + inner)),
                         channel(110 * ring + 40 * core + 215 * inner),
                         channel(34 * ring + 75 * core + 150 * inner));
        drawPair(panel, 2 - x, y, color);
        if (x) drawPair(panel, 2 + x, y, color);
        continue;
      }

      const float gold = band(d - u * 61, 4.1f) * goldGain;
      const float wave = band(d - u * 43, 11) * waveGain;
      const float trail = band(d - u * 27, 8) * trailGain;
      const auto drawWave = [&](uint8_t bar) {
        const CRGB& a = waveColors[bar];
        const CRGB& b = waveColors[4 - bar];
        drawPair(panel, bar, y, CRGB(
            channel(255 * flash + 255 * gold + a.r * wave + b.r * trail, fade),
            channel(244 * flash + 205 * gold + a.g * wave + b.g * trail, fade),
            channel(220 * flash + 105 * gold + a.b * wave + b.b * trail, fade)));
      };
      drawWave(2 - x);
      if (x) drawWave(2 + x);
    }
  }
}
}  // namespace BootSequence
