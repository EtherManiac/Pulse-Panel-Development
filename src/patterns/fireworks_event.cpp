#include "patterns/fireworks_event.h"

#include <math.h>

#include "config/led_config.h"

namespace {
constexpr float twoPi = 6.28318531f;
constexpr float barPitchIn = 17.0f / 4.0f;
constexpr float ledPitchIn = 38.0f / 59.0f;

float clamp01(float value) {
  return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

uint8_t scaledBrightness(uint8_t brightness, float envelope) {
  return static_cast<uint8_t>(brightness * clamp01(envelope));
}
}  // namespace

const FireworksEvent::Burst FireworksEvent::mainBursts_[maximumMainBursts] = {
    // launch, BURST, CRACKLE, x inches, y inches, palette, particles, radius
    {100, 385, 0,  -1.5f, 24.0f, 0, 24, 5},
    {1300, 1730, 2240, 1.0f, 26.0f, 0, 28, 5},
    {1950, 2235, 0,  1.5f, 22.5f, 1, 24, 5},
    {3300, 3720, 4230, -1.0f, 26.5f, 1, 28, 5},
    {4500, 4873, 0,  -1.5f, 24.0f, 2, 28, 5},
    {5350, 5764, 0,  1.5f, 27.0f, 3, 30, 5},
    {5940, 6241, 0,  0.0f, 23.0f, 1, 28, 5},
    {6900, 7232, 7269, -1.0f, 26.0f, 2, 30, 5},
    {7700, 8175, 0,  1.0f, 24.0f, 3, 30, 5},
    {8000, 8348, 0, -1.5f, 25.5f, 1, 30, 5},
    {8350, 8597, 0,  0.0f, 27.0f, 0, 32, 5},
};

void FireworksEvent::begin(LedPanel& panel) {
  active_ = false;
  audioExpected_ = false;
  for (Overlay& overlay : overlays_) overlay.active = false;
  panel.clear();
}

void FireworksEvent::trigger(uint32_t nowMs, bool audioStarted) {
  startedMs_ = nowMs;
  randomState_ = 0x90050001UL ^ (nowMs * 2654435761UL);
  audioExpected_ = audioStarted;
  for (Overlay& overlay : overlays_) overlay.active = false;
  active_ = true;
}

bool FireworksEvent::spawnOverlay(uint32_t nowMs) {
  if (!active_ || elapsedShowTime(nowMs) > totalDurationMs) return false;
  Overlay* selected = nullptr;
  for (Overlay& overlay : overlays_) {
    if (!overlay.active) { selected = &overlay; break; }
  }
  if (selected == nullptr) return false;

  // Keep overlay bursts along the outer bars and spread them across nearly
  // the full height, leaving the center of the main show unobstructed.
  constexpr float positions[][2] = {
      {-4.25f, 3.0f},  {4.25f, 3.0f},
      {-4.25f, 10.0f}, {4.25f, 10.0f},
      {-4.25f, 30.0f}, {4.25f, 30.0f},
      {-4.25f, 35.0f}, {4.25f, 35.0f},
  };
  constexpr uint8_t positionCount = sizeof(positions) / sizeof(positions[0]);
  const uint8_t position = randomByte(positionCount);
  selected->active = true;
  selected->launchMs = nowMs;
  selected->flightMs = static_cast<uint16_t>(250U + randomByte(151));
  selected->x = positions[position][0];
  selected->y = positions[position][1];
  selected->palette = randomByte(4);
  selected->particleCount = static_cast<uint8_t>(14U + randomByte(7));
  selected->radius = static_cast<uint8_t>(3U + randomByte(2));
  selected->crackle = randomByte(2) == 0;
  selected->seed = nextRandom();
  return true;
}

bool FireworksEvent::update(LedPanel& panel, uint32_t nowMs,
                            bool audioPlaying) {
  if (!active_) return false;
  panel.clear();
  const uint32_t showTime = elapsedShowTime(nowMs);
  const bool audioFinished = audioExpected_ && !audioPlaying && showTime > 9000U;
  const bool mainFinished = showTime > totalDurationMs || audioFinished;
  if (!mainFinished) renderMain(panel, showTime);

  bool overlaysActive = false;
  for (Overlay& overlay : overlays_) {
    if (!overlay.active) continue;
    const uint32_t age = nowMs - overlay.launchMs;
    if (age > static_cast<uint32_t>(overlay.flightMs) + 1500U) {
      overlay.active = false;
      continue;
    }
    overlaysActive = true;
    renderOverlay(panel, overlay, nowMs);
  }

  if (mainFinished && !overlaysActive) {
    active_ = false;
    panel.clear();
    return true;
  }
  return false;
}

void FireworksEvent::cancel() {
  active_ = false;
  audioExpected_ = false;
  for (Overlay& overlay : overlays_) overlay.active = false;
}

bool FireworksEvent::active() const { return active_; }

uint32_t FireworksEvent::elapsedShowTime(uint32_t nowMs) const {
  int32_t adjusted = static_cast<int32_t>(nowMs - startedMs_);
  adjusted += globalAudioStartupCompensationMs;
  return adjusted <= 0 ? 0U : static_cast<uint32_t>(adjusted);
}

void FireworksEvent::renderMain(LedPanel& panel, uint32_t showTimeMs) {
  for (const Burst& burst : mainBursts_) {
    const int32_t launchMs = static_cast<int32_t>(burst.launchMs) +
                             launchLeadTimeMs;
    const int32_t burstMs = static_cast<int32_t>(burst.burstMs) +
                            explosionCueOffsetMs;
    if (static_cast<int32_t>(showTimeMs) >= launchMs &&
        static_cast<int32_t>(showTimeMs) < burstMs) {
      renderRocket(panel, burst, showTimeMs);
    } else if (static_cast<int32_t>(showTimeMs) >= burstMs) {
      const uint32_t age = showTimeMs - static_cast<uint32_t>(burstMs);
      const bool crackle = burst.crackleMs != 0 &&
                           showTimeMs >= burst.crackleMs;
      const uint32_t lifetime = crackle ? 1450U : 1050U;
      if (age < lifetime) {
        const uint16_t crackleDelay =
            burst.crackleMs == 0 || burst.crackleMs <= burstMs
                ? 0
                : static_cast<uint16_t>(burst.crackleMs - burstMs);
        renderBurst(panel, burst.x, burst.y, burst.palette,
                    burst.particleCount, burst.radius, crackle,
                    crackleDelay, age,
                    burst.burstMs * 977U + burst.palette);
      }
    }
  }
}

void FireworksEvent::renderOverlay(LedPanel& panel, const Overlay& overlay,
                                   uint32_t nowMs) {
  const uint32_t age = nowMs - overlay.launchMs;
  if (age < overlay.flightMs) {
    const float progress = static_cast<float>(age) / overlay.flightMs;
    const float y = 2.0f + (overlay.y - 2.0f) * progress;
    drawRocketTrail(panel, overlay.x, y, progress,
                    paletteColor(overlay.palette, 0, 235));
    return;
  }
  renderBurst(panel, overlay.x, overlay.y, overlay.palette,
              overlay.particleCount, overlay.radius, overlay.crackle,
              overlay.crackle ? 350U : 0U, age - overlay.flightMs,
              overlay.seed);
}

void FireworksEvent::renderRocket(LedPanel& panel, const Burst& burst,
                                  uint32_t showTimeMs) {
  const int32_t launchMs = static_cast<int32_t>(burst.launchMs) +
                           launchLeadTimeMs;
  const int32_t burstMs = static_cast<int32_t>(burst.burstMs) +
                          explosionCueOffsetMs;
  const float progress = static_cast<float>(static_cast<int32_t>(showTimeMs) -
                                            launchMs) /
                         (burstMs - launchMs);
  const float y = 2.0f + (burst.y - 2.0f) * progress;
  drawRocketTrail(panel, burst.x, y, progress,
                  paletteColor(burst.palette, 0, 245));
}

void FireworksEvent::drawRocketTrail(LedPanel& panel, float x, float y,
                                     float progress, const CRGB& color) {
  drawPoint(panel, x, y, color, 1);
  if (progress > 0.10f) {
    drawPoint(panel, x, y - 2.0f, CRGB::blend(color, CRGB::Black, 150), 0);
  }
  if (progress > 0.25f) {
    drawPoint(panel, x, y - 4.0f, CRGB::blend(color, CRGB::Black, 205), 0);
  }
}

void FireworksEvent::renderBurst(LedPanel& panel, float x, float y,
                                 uint8_t palette, uint8_t particleCount,
                                 uint8_t radius, bool crackle,
                                 uint16_t crackleDelayMs, uint32_t ageMs,
                                 uint32_t seed) {
  const uint32_t lifetime = crackle ? 1450U : 1050U;
  const float age = clamp01(static_cast<float>(ageMs) / lifetime);
  const float expansion = age < 0.12f ? age / 0.12f : 1.0f;
  const float fade = age < 0.12f ? age / 0.12f : 1.0f - (age - 0.12f) / 0.88f;
  const uint8_t count = particleCount > 28 ? 28 : particleCount;
  for (uint8_t particle = 0; particle < count; ++particle) {
    const uint32_t particleSeed = seed + particle * 2654435761UL;
    const float angle = (twoPi * particle) / count +
                        static_cast<float>(particleSeed & 0xFFU) / 255.0f * 0.12f;
    const float speed = 0.72f + static_cast<float>((particleSeed >> 8) & 0xFFU) / 255.0f * 0.38f;
    const float distance = radius * expansion * speed;
    const float gravity = 3.2f * age * age;
    const float px = x + cosf(angle) * distance;
    const float py = y + sinf(angle) * distance - gravity;
    const uint8_t brightness = scaledBrightness(
        static_cast<uint8_t>(190U + ((particleSeed >> 16) & 0x3FU)), fade);
    CRGB particleColor = paletteColor(palette, particle, brightness);
    if (ageMs < 100U) {
      particleColor = CRGB(255, 225, 160);
      particleColor.nscale8_video(brightness);
    }
    drawPoint(panel, px, py, particleColor, particle < 8 ? 2 : 1);

    if (crackle && ageMs >= crackleDelayMs && particle % 3 == 0) {
      const float crackleAngle = angle + 0.45f;
      const float crackleDistance = distance * 0.55f;
      const uint8_t crackleBrightness = scaledBrightness(brightness, 0.65f);
      drawPoint(panel, px + cosf(crackleAngle) * crackleDistance,
                py + sinf(crackleAngle) * crackleDistance,
                paletteColor(palette, particle + 3, crackleBrightness), 0);
    }
  }
}

void FireworksEvent::drawPoint(LedPanel& panel, float x, float y,
                               const CRGB& color, uint8_t radius) {
  // Coordinates are physical inches: x is centered at zero and y is measured
  // from the bottom. Cull naturally outside the panel; never clamp a burst to
  // an edge pixel, which would make off-screen explosions look artificial.
  if (x < -8.5f || x > 8.5f || y < 0.0f || y > 38.0f) return;
  const int16_t centerPosition = static_cast<int16_t>(y / ledPitchIn + 0.5f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = bar * barPitchIn - 8.5f;
    const float horizontalDistance = fabsf(barX - x);
    const float horizontalReach = max(2.3f, (radius + 1.0f) * ledPitchIn);
    if (horizontalDistance > horizontalReach) continue;
    const uint8_t horizontalFade = horizontalDistance < 0.5f * ledPitchIn
        ? 255 : static_cast<uint8_t>(max(45.0f, 255.0f - horizontalDistance * 82.0f));
    for (int8_t offset = -static_cast<int8_t>(radius);
         offset <= static_cast<int8_t>(radius); ++offset) {
      const int16_t position = centerPosition + offset;
      if (position < 0 || position >= LedConfig::ledsPerBar) continue;
      const uint8_t verticalFade = radius == 0
          ? 255 : static_cast<uint8_t>(255U -
              (abs(offset) * 180U / (radius + 1U)));
      CRGB scaled = color;
      scaled.nscale8_video(min(horizontalFade, verticalFade));
      panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(position), scaled);
    }
  }
}

CRGB FireworksEvent::paletteColor(uint8_t palette, uint8_t particle,
                                  uint8_t brightness) const {
  CRGB color;
  switch (palette % 4U) {
    case 0: color = particle % 4U == 0 ? CRGB::White : CRGB(255, 170, 35); break;
    case 1: color = particle % 4U == 0 ? CRGB(255, 220, 120) : CRGB(255, 45, 24); break;
    case 2: color = particle % 4U == 0 ? CRGB::White : CRGB(25, 150, 255); break;
    default: color = particle % 4U == 0 ? CRGB::White : CRGB(190, 30, 255); break;
  }
  color.nscale8_video(brightness);
  return color;
}

uint32_t FireworksEvent::nextRandom() {
  randomState_ = randomState_ * 1664525UL + 1013904223UL;
  return randomState_;
}

uint8_t FireworksEvent::randomByte(uint8_t limit) {
  return limit == 0 ? 0 : static_cast<uint8_t>(nextRandom() % limit);
}
