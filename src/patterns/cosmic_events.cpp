#include "patterns/cosmic_events.h"

#include <math.h>

namespace CosmicEvents {
namespace {
// Shared physical coordinates, with logical LED zero at the bottom.
constexpr float halfHeight = 38.0f / 17.0f;
constexpr float cornerRadius = 2.45f;
constexpr float barPitch = 2.0f / (LedConfig::barCount - 1);
constexpr float rowPitch = 2.0f * halfHeight / (LedConfig::ledsPerBar - 1);

float unit(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }

float ramp(float value, float start, float end) {
  return unit((value - start) / (end - start));
}

float smooth(float x) { return x * x * (3.0f - 2.0f * x); }

float band(float distance, float center, float halfWidth) {
  return smooth(unit(1.0f - fabsf(distance - center) / halfWidth));
}

CRGB mix(CRGB a, CRGB b, float fraction) {
  return CRGB::blend(a, b, static_cast<uint8_t>(unit(fraction) * 255.0f));
}

CRGB dim(CRGB color, float level) {
  color.nscale8(static_cast<uint8_t>(unit(level) * 255.0f));
  return color;
}

// FastLED's byte phase wraps every turn, including for negative phases.
float wave(float turns) {
  const auto phase = static_cast<int32_t>(turns * 256.0f);
  return sin8(static_cast<uint8_t>(phase)) * (1.0f / 255.0f);
}

// Octant reduction and a polynomial atan approximation in turns.
float angle(float x, float y) {
  const float ax = fabsf(x), ay = fabsf(y);
  const float major = max(ax, ay);
  if (major == 0) return 0;
  const float q = min(ax, ay) / major;
  float a = q * (0.125f + 0.04345f * (1.0f - q));
  if (ay > ax) a = 0.25f - a;
  if (x < 0) a = 0.5f - a;
  return y < 0 ? -a : a;
}

// Integral of a quartic speed ramp. Seeking or missing a frame never
// changes the phase at a given soundtrack timestamp.
float cycles(float seconds, float duration, float initial, float peak) {
  const float p = seconds / duration;
  return seconds * (initial + (peak - initial) * p * p * p * p / 5.0f);
}

template <typename Shader>
void drawPanel(LedPanel& panel, const Shader& pixel) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = bar * barPitch - 1.0f;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float y = row * rowPitch - halfHeight;
      const float r = sqrtf(x * x + y * y);
      panel.setBarPixel(bar, row, pixel(x, y, r));
    }
  }
}

constexpr CRGB indigo(25, 8, 65), purple(100, 40, 220), lavender(180, 115, 255);
constexpr CRGB ice(65, 200, 255), hotMatter(235, 220, 255);

void drawDisk(LedPanel& panel, uint16_t ms) {
  using namespace BlackHole;
  constexpr float tilt = tiltDegrees * 0.017453293f;
  const float cs = cosf(tilt), sn = sinf(tilt);
  constexpr uint16_t collapseMs = implosionMs - collapseDurationMs;
  const float form = smooth(ramp(ms, 0, 2000));
  const float unstable = ramp(ms, 5000, collapseMs);
  const float collapse = smooth(ramp(ms, collapseMs, implosionMs));
  const float size = (0.32f + 0.68f * form) * (1.0f - 0.82f * collapse);
  const float inverseSize = 1.0f / size;
  const float turns = cycles(ms * 0.001f, implosionMs * 0.001f,
                             initialTurnsPerSecond, maximumTurnsPerSecond);
  const float inflow = turns * 0.8f + ms * 0.00023f;
  const float density = matterDensity * ramp(ms, 2000, 2900) *
                        (0.58f + 0.42f * unstable) * (1.0f - collapse);
  const float hole = voidRadius * size * (1.0f - collapse);

  drawPanel(panel, [=](float x, float y, float r) {
    const float u = (x * cs + y * sn) * inverseSize;
    const float v = (y * cs - x * sn) * aspectRatio * inverseSize;
    const float radius = sqrtf(u * u + v * v);
    CRGB color = CRGB::Black;

    // Two winding streams with closer, brighter trailing knots as the
    // rotation accelerates. Constant phase travels toward smaller radii.
    if (density > 0 && r > hole) {
      const float spiral = 2.0f * angle(x, y) + r * 1.32f + inflow;
      const float arm = wave(spiral);
      const float knot = wave(spiral * 2.0f + r * 1.8f + inflow);
      const float strength = 0.52f * density * ramp(r, hole, hole + 0.3f) *
          (arm * arm * arm * (0.35f + 0.55f * knot) + unstable * 0.25f * knot);
      color = dim(mix(indigo, ice, arm * knot), strength);
    }

    // Feather the ends into the outer columns on this sparse five-bar grid.
    const float edge = 0.075f + 0.19f * unit(fabsf(u));
    const float ring = ramp(radius, innerRadius - 0.08f, innerRadius) *
                       (1.0f - ramp(radius, outerRadius - 0.04f, outerRadius + edge));
    if (ring > 0) {
      const float a = angle(u, v);
      const float inner = 1.0f - ramp(radius, innerRadius, outerRadius);
      const float outerBand = wave(2.0f * (a - turns) + inner * 0.24f);
      const float innerBand = wave(a - turns * (1.0f + differentialRotation));
      const float light = outerBand + (innerBand - outerBand) * inner;
      CRGB disk = mix(purple, lavender, light);
      disk = mix(disk, ice, light * light * outerBand);
      disk = mix(disk, hotMatter, inner * unstable * 0.75f + collapse);
      const float front = ramp(-v, -0.15f, 0.2f);
      const float gain = (0.49f + 0.51f * light + inner * unstable * 0.32f) *
                         (0.64f + front * 0.36f) + collapse * 0.6f;
      color = mix(color, dim(disk, gain), ring);
    }
    // Let the near lip cross the lower rim, leaving a black circular core.
    if (r < hole && !(v < 0 && ring > 0 && r > hole * 0.78f)) {
      color = CRGB::Black;
    }
    if (collapse > 0) {
      const float core = band(r, 0, 0.55f * size);
      color = mix(color, hotMatter, collapse * collapse * core);
    }
    return dim(color, form);
  });
}

constexpr CRGB deepRed(115, 18, 25), orange(255, 75, 15), gold(255, 180, 30);
constexpr CRGB paleGold(255, 230, 140), starWhite(255, 250, 235);
constexpr CRGB clouds[] = {
    CRGB(255, 95, 30), CRGB(255, 205, 45), CRGB(255, 55, 155),
    CRGB(145, 45, 255), CRGB(45, 90, 255), CRGB(35, 215, 245),
    CRGB(65, 225, 170)};

void drawStar(LedPanel& panel, uint16_t ms) {
  using namespace Supernova;
  const float form = ramp(ms, 0, 2000);
  const float buildup = ramp(ms, 2000, 5000);
  const float unstable = ramp(ms, 5000, explosionMs);
  const float phase = cycles(ms * 0.001f, explosionMs * 0.001f,
                             initialPulseHz, maximumPulseHz);
  const float pulse = wave(phase);
  const float growth = 0.30f * form + 0.46f * buildup + 0.24f * unstable;
  const float energy = 0.14f + 0.43f * buildup + 0.43f * unstable;
  const float radius = (initialRadius + (maximumRadius - initialRadius) * growth) *
                       (1.0f - 0.15f * energy * (1.0f - pulse) * (1.0f - unstable));
  const float corona = coronaThickness * (0.48f + growth + energy * pulse * 0.3f);
  const float flare = flareIntensity * buildup * (0.48f + 0.52f * unstable);
  const float level = 0.48f + 0.30f * form + 0.10f * buildup + 0.12f * unstable;

  drawPanel(panel, [=](float x, float y, float r) -> CRGB {
    if (r < radius) {
      const float core = smooth(unit(1.0f - r / radius));
      return dim(mix(gold, starWhite, unit(core * 1.6f + unstable * 0.5f)), level);
    }
    if (r > radius + corona + flare) return CRGB::Black;
    float reach = corona;
    if (flare > 0) {
      const float a = angle(x, y);
      const float ray = wave(5.0f * a + phase * 0.13f + r * 0.17f);
      const float burst = wave(phase - 3.0f * a);
      reach += flare * ray * ray * ray * ray * burst;
    }
    const float heat = unit(1.0f - (r - radius) / reach);
    CRGB rim = mix(deepRed, orange, heat);
    rim = mix(rim, gold, heat * heat * heat);
    return dim(rim, heat * level);
  });
}

CRGB nebula(float x, float y, float drift) {
  using namespace Supernova;
  const float fold = wave(0.37f * x - 0.22f * y + drift);
  const float veil = wave(0.26f * x + 0.43f * y + fold * 0.4f - drift);
  const float hue = unit(0.5f + 0.185f * y + 0.16f * x +
                         0.24f * (fold - 0.5f) + 0.11f * (veil - 0.5f));
  const float index = hue * 6.0f;
  const uint8_t stop = min<uint8_t>(5, static_cast<uint8_t>(index));
  CRGB color = mix(clouds[stop], clouds[stop + 1], index - stop);
  color = CRGB::blend(CRGB(200, 200, 200), color, nebulaSaturation);
  return dim(color, (nebulaBrightness / 255.0f) *
                    (0.30f + 0.44f * veil + 0.26f * fold));
}

void drawWavesAndNebula(LedPanel& panel, uint16_t ms) {
  using namespace Supernova;
  constexpr uint16_t primaryMs = explosionMs + explosionDurationMs;
  constexpr uint16_t secondaryMs = secondaryEmissionsMs[0];
  constexpr float crestWidth = shockwaveHalfWidth * 1.45f;
  constexpr float wakeOffset = 0.55f;
  constexpr float wakeWidth = 0.95f;
  constexpr uint8_t count = sizeof(secondaryEmissionsMs) / sizeof(secondaryEmissionsMs[0]);
  static_assert(count == 4, "One emission for each of magenta, violet, blue and cyan");
  const float primary = ramp(ms, primaryMs, secondaryMs);
  const CRGB crest = primary < 0.5f ? mix(starWhite, paleGold, primary * 2.0f)
                                     : mix(paleGold, orange, primary * 2.0f - 1.0f);
  const float front = (ms - primaryMs) * 0.001f * shockwaveSpeed;
  float radii[count];
  for (uint8_t i = 0; i < count; ++i) {
    radii[i] = (static_cast<int32_t>(ms) - secondaryEmissionsMs[i]) *
               0.001f * shockwaveSpeed;
  }
  const float drift = (static_cast<int32_t>(ms) - secondaryMs) *
                      0.001f * driftTurnsPerSecond;
  const float waveLevel = 1.0f - smooth(ramp(ms, 7400, 7500));
  const float reveal = smooth(ramp(ms, secondaryMs, 7500));
  const float fade = 1.0f - smooth(ramp(ms, 9000, durationMs));
  drawPanel(panel, [&](float x, float y, float r) {
    if (ms < secondaryMs) {
      // A warm, rapidly dimming sky bridges the flash and the moving crest.
      const float sky = (1.0f - primary) * (1.0f - primary);
      const float ring = band(r, front, shockwaveHalfWidth);
      const float ember = 0.12f * unit(1.0f - r) * primary;
      return mix(dim(mix(orange, paleGold, sky), sky * 0.72f + ember), crest, ring);
    }

    CRGB color = dim(nebula(x, y, drift), reveal);
    if (ms < 7500) {
      for (uint8_t i = 0; i < count; ++i) {
        if (radii[i] < 0 || fabsf(r - radii[i]) > max(crestWidth, wakeWidth + wakeOffset)) {
          continue;
        }
        const float edge = band(r, radii[i], crestWidth);
        const float wake = band(r, radii[i] - wakeOffset, wakeWidth);
        color = mix(color, clouds[i + 2], waveLevel * (0.84f * edge + 0.22f * wake));
      }
    }
    return dim(color, fade);
  });

  // Sparse, fixed stars outlast the surrounding gas briefly.
  if (ms >= 7500) {
    const float stars = ramp(ms, 7500, 7850) * (1.0f - smooth(ramp(ms, 9440, durationMs)));
    const CRGB light = dim(CRGB(215, 232, 255), 0.82f * stars);
    panel.blendBarPixelByMaximum(0, 43, light);
    panel.blendBarPixelByMaximum(1, 12, light);
    panel.blendBarPixelByMaximum(2, 54, light);
    panel.blendBarPixelByMaximum(3, 34, light);
    panel.blendBarPixelByMaximum(4, 19, light);
  }
}
}  // namespace

bool blackHole(LedPanel& panel, uint32_t elapsedMs) {
  using namespace BlackHole;
  const int32_t ms = static_cast<int32_t>(elapsedMs) + timingOffsetMs;
  if (elapsedMs >= durationMs || ms >= durationMs) {
    panel.clear();
    return elapsedMs >= durationMs;
  }
  if (ms < implosionMs) {
    drawDisk(panel, max<int32_t>(0, ms));
  } else if (ms < 8000) {
    const float flash = (implosionBrightness / 255.0f) *
                        (1.0f - smooth(ramp(ms, implosionMs, 8000)));
    drawPanel(panel, [=](float, float, float r) {
      const float core = unit(1.0f - r / 0.83f);
      return dim(mix(purple, hotMatter, unit(core * 1.6f)), flash * smooth(core));
    });
  } else {
    const float residual = 1.0f - smooth(ramp(ms, 8000, 9850));
    drawPanel(panel, [=](float, float, float r) {
      const float glow = 0.13f * band(r, 0.57f, 0.17f) + 0.06f * unit(1.0f - r);
      return dim(purple, residual * glow);
    });
  }
  return false;
}

bool supernova(LedPanel& panel, uint32_t elapsedMs) {
  using namespace Supernova;
  const int32_t ms = static_cast<int32_t>(elapsedMs) + timingOffsetMs;
  if (elapsedMs >= durationMs || ms >= durationMs || ms < 0) {
    panel.clear();
    return elapsedMs >= durationMs;
  }
  if (ms < explosionMs) {
    drawStar(panel, ms);
  } else if (ms < explosionMs + explosionDurationMs) {
    drawPanel(panel, [](float, float, float r) {
      const float edge = smooth(ramp(r, 0.78f, cornerRadius));
      return dim(mix(starWhite, paleGold, edge), explosionBrightness / 255.0f);
    });
  } else {
    drawWavesAndNebula(panel, ms);
  }
  return false;
}
}  // namespace CosmicEvents
