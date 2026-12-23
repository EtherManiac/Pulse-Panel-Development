#include "apps/pattern_preview/new_music_patterns.h"

#include <FastLED.h>
#include <math.h>

#include "config/led_config.h"

namespace {
constexpr uint8_t allBars = (1U << LedConfig::barCount) - 1U;
constexpr uint16_t centerPosition = (LedConfig::ledsPerBar - 1) / 2;

// Fire / Energy tuning controls. These are deliberately grouped here so the
// simulation can be tuned without changing the renderer structure.
namespace FireParameters {
constexpr uint16_t frameIntervalMs = 35;
constexpr uint8_t cooling = 14;
constexpr uint8_t flickerIntensity = 28;
constexpr uint8_t baseHeat = 205;
constexpr uint8_t baseVariation = 32;
constexpr uint8_t sparkChancePercent = 8;
constexpr uint8_t maxSparks = 8;
constexpr uint16_t sparkLifetimeMs = 1150;
constexpr uint8_t audioInfluencePercent = 24;
}  // namespace FireParameters

const char* const patternNames[newMusicPatternCount] = {
    "21 Double Helix",       "22 Gyroscope",            "23 Warp Tunnel",
    "24 Bouncing Orb",       "25 Rotating Pinwheel",    "26 Ocean Wave",
    "28 Elastic Space Grid",
    "05 Breathing",          "06 Color Flow",            "07 Comet Trails",
    "08 Radiating Sunrise",  "09 Scanner",               "10 Twinkle",
    "11 Fire / Energy",      "13 Bar Wave",              "15 Falling Blocks",
    "16 Negative Space",     "17 Orbit",                  "19 Interference Lattice",
    "20 Mosaic Morph",
    "Aurora Borealis",
    "Liquid Chamber",
    "Beat Reactor",
    "Dual Currents",
    "Iridescent Liquid",
    "Chemical Reaction",
    "Shifting Dunes",
    "Bioluminescent Growth",
    "Crystal Growth",
    "Atmospheric Storm",
    "Spectral Refraction",
};

uint8_t scaled(uint8_t value, uint8_t low, uint8_t high) {
  return static_cast<uint8_t>(low +
                              (static_cast<uint16_t>(value) * (high - low)) /
                                  255U);
}

CRGB fireColor(uint8_t heat) {
  CRGB color;
  if (heat < 48) {
    // Cooler upper flame: keep the low end dark red rather than blue. Blue is
    // reserved for the hottest base region below.
    color = CRGB::blend(CRGB(18, 0, 0), CRGB(95, 0, 0),
                        static_cast<uint8_t>((heat * 255U) / 48U));
  } else if (heat < 120) {
    color = CRGB::blend(CRGB(150, 0, 0), CRGB(255, 70, 0),
                        static_cast<uint8_t>(((heat - 48U) * 255U) / 72U));
  } else if (heat < 205) {
    color = CRGB::blend(CRGB(255, 70, 0), CRGB(255, 205, 12),
                        static_cast<uint8_t>(((heat - 120U) * 255U) / 85U));
  } else if (heat < 235) {
    // The hottest region transitions through white into blue-white at the
    // base, so the blue sits beside the white-hot core rather than at the tip.
    color = CRGB::blend(CRGB(255, 245, 205), CRGB(175, 225, 255),
                        static_cast<uint8_t>(((heat - 205U) * 255U) / 30U));
  } else {
    color = CRGB::blend(CRGB(175, 225, 255), CRGB(50, 125, 255),
                        static_cast<uint8_t>(((heat - 235U) * 255U) / 20U));
  }

  const uint8_t brightness = static_cast<uint8_t>(20U +
                                                   (static_cast<uint16_t>(heat) *
                                                    220U) /
                                                       255U);
  color.nscale8_video(brightness);
  return color;
}
}  // namespace

const char* newMusicPatternName(NewMusicPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  return index < newMusicPatternCount ? patternNames[index] : "Unknown";
}

NewMusicPattern::NewMusicPattern(NewMusicPatternId id) : id_(id) {}

void NewMusicPattern::setPattern(NewMusicPatternId id) { id_ = id; }

NewMusicPatternId NewMusicPattern::id() const { return id_; }

void NewMusicPattern::begin(LedPanel&, const VisualContext& context) {
  startedMs_ = context.nowMs;
  lastStepMs_ = context.nowMs;
  if (id_ >= NewMusicPatternId::AuroraBorealis) {
    if (id_ == NewMusicPatternId::BeatReactor ||
        id_ == NewMusicPatternId::DualCurrents) beat_ = {};
    if (id_ == NewMusicPatternId::LiquidChamber) chooseLiquidPalette();
    return;
  }
  // Keep each activation coherent, but allow parameterized patterns to take
  // on a fresh palette/pace when the playlist returns to them.
  randomState_ = (0x13579BDFU + static_cast<uint8_t>(id_) * 7919U) ^
                 (context.nowMs * 2654435761UL);
  paletteHue_ = static_cast<uint8_t>(90 + randomByte(120));
  direction_ = randomByte(2);
  for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
    state_[index] = 0;
  }
  for (uint8_t index = 0; index < particleCount; ++index) {
    particleBornMs_[index] = 0;
    particlePosition_[index] = 0;
    particleHue_[index] = 0;
    particleActive_[index] = 0;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    // Give each bar its own phase, speed, size, hue, and brightness so the
    // blocks feel like a loose visual system instead of five synchronized
    // copies of the same animation.
    blockPeriodMs_[bar] = static_cast<uint16_t>(1200U + nextRandom() % 1701U);
    blockStartedMs_[bar] = context.nowMs - nextRandom() % blockPeriodMs_[bar];
    blockSize_[bar] = static_cast<uint8_t>(2U + randomByte(7));
    blockHue_[bar] = static_cast<uint8_t>(paletteHue_ + bar * 18U +
                                           randomByte(28));
    blockBrightness_[bar] = static_cast<uint8_t>(135U + randomByte(86));
    fireBaseHeat_[bar] = FireParameters::baseHeat;
    negativeSpacePeriodMs_[bar] =
        static_cast<uint16_t>(2800U + nextRandom() % 2201U);
  }

  oceanPrimaryPeriodMs_ = static_cast<uint16_t>(2000U + nextRandom() % 3001U);
  oceanSecondaryPeriodMs_ = static_cast<uint16_t>(4000U + nextRandom() % 6001U);
  oceanWavelength_ = static_cast<uint8_t>(19U + nextRandom() % 28U);
  oceanDirection_ = (nextRandom() & 1U) == 0U ? -1 : 1;
  oceanDiagonalSlope_ = static_cast<int8_t>(nextRandom() % 7U) - 3;

  if (id_ == NewMusicPatternId::ElasticSpaceGrid) {
    // Give each strand its own related-but-distinct hue. The previous
    // renderer used only small fixed hue steps, which made the grid read as
    // one narrow-color band.
    for (uint8_t strand = 0; strand < 9; ++strand) {
      elasticHue_[strand] = static_cast<uint8_t>(
          paletteHue_ + strand * 18U + randomByte(34));
    }
  }

  if (id_ == NewMusicPatternId::MosaicMorph) {
    for (uint8_t tile = 0; tile < LedConfig::ledCount / 6; ++tile) {
      state_[tile] = static_cast<uint8_t>(paletteHue_ + randomByte(70));
    }
  }
}

bool NewMusicPattern::update(LedPanel& panel, const VisualContext& context) {
  panel.clear();
  const uint32_t elapsedMs = context.nowMs - startedMs_;

  switch (id_) {
    case NewMusicPatternId::DoubleHelix:
      renderDoubleHelix(panel, elapsedMs);
      break;
    case NewMusicPatternId::Gyroscope:
      renderGyroscope(panel, elapsedMs);
      break;
    case NewMusicPatternId::WarpTunnel:
      renderWarpTunnel(panel, elapsedMs);
      break;
    case NewMusicPatternId::BouncingOrb:
      renderBouncingOrb(panel, elapsedMs);
      break;
    case NewMusicPatternId::RotatingPinwheel:
      renderRotatingPinwheel(panel, elapsedMs);
      break;
    case NewMusicPatternId::OceanWave:
      renderOceanWave(panel, elapsedMs, context);
      break;
    case NewMusicPatternId::ElasticSpaceGrid:
      renderElasticSpaceGrid(panel, elapsedMs);
      break;
    case NewMusicPatternId::Breathing:
      renderBreathing(panel, elapsedMs);
      break;
    case NewMusicPatternId::ColorFlow:
      renderColorFlow(panel, elapsedMs);
      break;
    case NewMusicPatternId::CometTrails:
      renderCometTrails(panel, elapsedMs);
      break;
    case NewMusicPatternId::RadiatingSunrise:
      renderRadiatingSunrise(panel, elapsedMs);
      break;
    case NewMusicPatternId::Scanner:
      renderScanner(panel, elapsedMs);
      break;
    case NewMusicPatternId::Twinkle:
      renderTwinkle(panel, context.nowMs);
      break;
    case NewMusicPatternId::FireEnergy:
      renderFireEnergy(panel, context.nowMs, context);
      break;
    case NewMusicPatternId::BarWave:
      renderBarWave(panel, elapsedMs);
      break;
    case NewMusicPatternId::FallingBlocks:
      renderFallingBlocks(panel, context.nowMs);
      break;
    case NewMusicPatternId::NegativeSpace:
      renderNegativeSpace(panel, elapsedMs);
      break;
    case NewMusicPatternId::Orbit:
      renderOrbit(panel, elapsedMs);
      break;
    case NewMusicPatternId::InterferenceLattice:
      renderInterferenceLattice(panel, elapsedMs);
      break;
    case NewMusicPatternId::MosaicMorph:
      renderMosaicMorph(panel, elapsedMs);
      break;
    case NewMusicPatternId::AuroraBorealis:
    case NewMusicPatternId::LiquidChamber:
    case NewMusicPatternId::BeatReactor:
    case NewMusicPatternId::DualCurrents:
    case NewMusicPatternId::IridescentLiquid:
    case NewMusicPatternId::ChemicalReaction:
    case NewMusicPatternId::ShiftingDunes:
    case NewMusicPatternId::BioluminescentGrowth:
    case NewMusicPatternId::CrystalGrowth:
    case NewMusicPatternId::AtmosphericStorm:
    case NewMusicPatternId::SpectralRefraction:
      renderPlaylistVisual(panel, context, elapsedMs);
      break;
    case NewMusicPatternId::Count:
      break;
  }
  return false;
}

void NewMusicPattern::renderDoubleHelix(LedPanel& panel, uint32_t elapsedMs) {
  const float phase = elapsedMs * 0.0015708f;
  for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
    const float y = static_cast<float>(row) - 29.5f;
    const float strandPhase = phase + y * 0.22f;
    const float x = sinf(strandPhase) * 10.5f;
    const float opposite = x * -1.0f;
    const uint8_t nearA = static_cast<uint8_t>(150 + (sinf(strandPhase) + 1.0f) * 45.0f);
    const uint8_t nearB = static_cast<uint8_t>(150 + (sinf(strandPhase + 3.14159f) + 1.0f) * 45.0f);
    drawSpatialPoint(panel, x, row, hueColor(paletteHue_, nearA));
    drawSpatialPoint(panel, opposite, row,
                     hueColor(static_cast<uint8_t>(paletteHue_ + 90), nearB));
    if ((row % 8) == 0) {
      const CRGB rung = hueColor(static_cast<uint8_t>(paletteHue_ + 35), 80);
      drawSpatialPoint(panel, x * 0.5f, row, rung);
    }
  }
}

void NewMusicPattern::renderGyroscope(LedPanel& panel, uint32_t elapsedMs) {
  // Treat the five bars as a narrow clock face. The hand follows an
  // elliptical projection so the circular motion remains visible on the
  // panel's tall physical geometry.
  constexpr float pi = 3.14159265f;
  constexpr float twoPi = 6.28318531f;
  const float centerY = 29.5f;
  const float spin = fmodf(elapsedMs * 0.0021f, twoPi) - pi * 0.5f;

  for (uint8_t tick = 0; tick < 12; ++tick) {
    const float angle = tick * (twoPi / 12.0f) - pi * 0.5f;
    drawSpatialPoint(panel, cosf(angle) * 11.5f,
                     centerY + sinf(angle) * 24.0f,
                     hueColor(static_cast<uint8_t>(paletteHue_ + 28), 42));
  }

  for (uint8_t segment = 0; segment <= 32; ++segment) {
    const float progress = segment / 32.0f;
    const uint8_t brightness = static_cast<uint8_t>(70.0f + progress * 165.0f);
    drawSpatialPoint(panel, cosf(spin) * 11.5f * progress,
                     centerY + sinf(spin) * 24.0f * progress,
                     hueColor(static_cast<uint8_t>(paletteHue_ + 20), brightness));
  }

  // A short counterweight and bright hub make the hand read as a clock hand.
  for (uint8_t segment = 1; segment <= 8; ++segment) {
    const float progress = segment / 8.0f;
    drawSpatialPoint(panel, -cosf(spin) * 4.0f * progress,
                     centerY - sinf(spin) * 4.0f * progress,
                     hueColor(static_cast<uint8_t>(paletteHue_ + 20), 90));
  }
  drawSpatialPoint(panel, 0.0f, centerY,
                   hueColor(static_cast<uint8_t>(paletteHue_ + 45), 255));
}

void NewMusicPattern::renderWarpTunnel(LedPanel& panel, uint32_t elapsedMs) {
  for (uint8_t frame = 0; frame < 4; ++frame) {
    const float depth = fmodf(elapsedMs * 0.00032f + frame * 0.24f, 1.0f);
    const float halfWidth = 1.8f + depth * 11.0f;
    const float halfHeight = 3.0f + depth * 25.0f;
    const uint8_t brightness = static_cast<uint8_t>(35 + depth * 150.0f);
    const CRGB color = hueColor(static_cast<uint8_t>(paletteHue_ + frame * 9U),
                                brightness);
    for (uint8_t sample = 0; sample < 12; ++sample) {
      const float t = sample / 11.0f;
      drawSpatialPoint(panel, -halfWidth + 2.0f * halfWidth * t,
                       29.5f - halfHeight, color);
      drawSpatialPoint(panel, -halfWidth + 2.0f * halfWidth * t,
                       29.5f + halfHeight, color);
      drawSpatialPoint(panel, -halfWidth, 29.5f - halfHeight + 2.0f * halfHeight * t,
                       color);
      drawSpatialPoint(panel, halfWidth, 29.5f - halfHeight + 2.0f * halfHeight * t,
                       color);
    }
  }
}

void NewMusicPattern::renderBouncingOrb(LedPanel& panel, uint32_t elapsedMs) {
  const float phase = fmodf(elapsedMs * 0.00273f, 6.283185f);
  const float bounce = fabsf(sinf(phase));
  const float x = sinf(elapsedMs * 0.0011f) * 9.0f;
  const float y = 9.0f + bounce * 38.0f;
  const float radius = 3.6f + (sinf(elapsedMs * 0.001f) + 1.0f) * 1.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = (static_cast<int8_t>(bar) - 2) * 6.6f;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float dy = static_cast<float>(row) - y;
      const float dx = barX - x;
      const float distance = sqrtf(dx * dx + dy * dy);
      if (distance <= radius + 1.5f) {
        const uint8_t brightness = static_cast<uint8_t>(
            constrain(230.0f - distance * 38.0f, 20.0f, 230.0f));
        panel.setBarPixel(bar, row,
                          hueColor(static_cast<uint8_t>(paletteHue_ + 12), brightness));
      }
    }
  }
}

void NewMusicPattern::renderRotatingPinwheel(LedPanel& panel, uint32_t elapsedMs) {
  const float rotation = elapsedMs * 0.00125f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = (static_cast<int8_t>(bar) - 2) * 6.6f;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float y = static_cast<float>(row) - 29.5f;
      const float radius = sqrtf(x * x + y * y);
      if (radius < 2.0f || radius > 24.0f) continue;
      const float angle = atan2f(y, x) + rotation;
      const float blade = fabsf(sinf(angle * 1.5f));
      if (blade < 0.72f) continue;
      const uint8_t brightness = static_cast<uint8_t>(
          constrain(185.0f - radius * 3.0f, 25.0f, 185.0f));
      panel.setBarPixel(bar, row,
                        hueColor(static_cast<uint8_t>(paletteHue_ + radius * 2.0f),
                                 brightness));
    }
  }
}

void NewMusicPattern::renderOceanWave(LedPanel& panel, uint32_t elapsedMs,
                                       const VisualContext& context) {
  constexpr float twoPi = 6.28318531f;
  constexpr float pi = 3.14159265f;

  // Horizontal coordinates are expressed in vertical-LED units. One bar is
  // about 6.6 vertical LED pitches away from the next, matching the panel's
  // approximately 17 x 38 inch physical aspect ratio.
  const float audioLevel = constrain(context.audio.level, 0.0f, 1.0f);
  const float audioInfluence = audioLevel * 0.40f;
  const uint8_t oceanHue = static_cast<uint8_t>(150U + (paletteHue_ % 18U));
  const float travelSpan = 40.0f;
  const float travelSpeed = 1.0f + audioInfluence * 0.22f;
  const float secondaryPhase =
      elapsedMs * twoPi / oceanSecondaryPeriodMs_ *
      (1.0f + audioInfluence * 0.12f);

  // Draw distant swells first. The nearer layers are drawn afterward and
  // overwrite their lower water, creating the occlusion of a real wave face.
  for (int8_t layer = 4; layer >= 0; --layer) {
    const float depth = static_cast<float>(4 - layer) / 4.0f;
    float travel = fmodf(
        static_cast<float>(oceanDirection_) *
            (elapsedMs / static_cast<float>(oceanPrimaryPeriodMs_)) *
            travelSpan * travelSpeed + layer * 6.5f,
        travelSpan);
    if (travel < 0.0f) travel += travelSpan;
    const float crestCenter = travel - travelSpan * 0.5f;
    const float growth = sinf((travel / travelSpan) * pi);
    const float swellPhase = secondaryPhase * 0.58f + layer * 1.37f;
    const float waveHeight = (5.5f + depth * 1.5f + audioInfluence * 3.0f) *
                             (0.42f + growth * 0.58f);
    const float backWidth = static_cast<float>(oceanWavelength_) *
                            (0.70f + depth * 0.08f);
    const float frontWidth = static_cast<float>(oceanWavelength_) *
                             (0.16f + depth * 0.025f);
    const float baseHeight = 18.0f + layer * 4.0f;
    const uint8_t bodyBrightness = static_cast<uint8_t>(
        42.0f + depth * 34.0f + growth * 14.0f);

    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const float x = (static_cast<int8_t>(bar) - 2) * 6.6f;
      const float direction = static_cast<float>(oceanDirection_);
      const float distance = (x - crestCenter) * direction;

      // The rear shoulder rises gradually. The front face then drops sharply,
      // while the small exponential lip creates the curl before breaking.
      float profile = 0.0f;
      if (distance > -backWidth && distance <= 0.0f) {
        const float t = (distance + backWidth) / backWidth;
        const float smooth = t * t * (3.0f - 2.0f * t);
        profile = powf(smooth, 1.25f);
      } else if (distance > 0.0f && distance < frontWidth) {
        const float t = distance / frontWidth;
        profile = 1.0f - sqrtf(t);
      }

      const float curlWidth = frontWidth * 0.24f;
      const float curlCenter = frontWidth * 0.20f;
      const float curlDistance = (distance - curlCenter) / curlWidth;
      const float curl = expf(-(curlDistance * curlDistance)) * 0.24f;
      profile += curl;

      const float slowSwell =
          sinf(x * 0.105f + swellPhase) * (1.2f + depth * 0.6f) +
          sinf(x * 0.19f - swellPhase * 0.47f + layer) * 0.7f;
      const int16_t surface = static_cast<int16_t>(constrain(
          baseHeight + slowSwell + profile * waveHeight, 2.0f, 57.0f));

      const uint8_t bodyHue = static_cast<uint8_t>(
          oceanHue - static_cast<uint8_t>(constrain(profile * 24.0f, 0.0f,
                                                    24.0f)) +
          layer * 2U);
      drawBarRange(panel, bar, 0, static_cast<uint16_t>(surface),
                   hueColor(bodyHue, bodyBrightness));

      // Shade the upper face from deep blue through turquoise/cyan as it
      // turns toward the viewer.
      const uint8_t shoulderRows = 5;
      const uint16_t shoulderStart = surface > shoulderRows
                                         ? static_cast<uint16_t>(surface - shoulderRows)
                                         : 0;
      for (uint16_t row = shoulderStart; row < static_cast<uint16_t>(surface);
           ++row) {
        const float shoulder =
            static_cast<float>(row - shoulderStart) / shoulderRows;
        const uint8_t shoulderHue = static_cast<uint8_t>(
            oceanHue - static_cast<uint8_t>(shoulder * 20.0f) + layer * 2U);
        panel.setBarPixel(
            bar, row,
            hueColor(shoulderHue,
                     static_cast<uint8_t>(bodyBrightness + shoulder * 42.0f)));
      }

      // Foam is concentrated on the steep front and curl, not spread across
      // every crest. This keeps white-hot pixels scarce and readable.
      float foam = 0.0f;
      if (distance > 0.0f && distance < frontWidth * 0.78f) {
        const float foamPosition = distance / (frontWidth * 0.78f);
        foam = (1.0f - fabsf(foamPosition - 0.25f) / 0.75f) * growth;
        foam = constrain(foam, 0.0f, 1.0f);
      }
      if (foam > 0.08f) {
        const uint8_t foamRows = static_cast<uint8_t>(1U + foam * 3.0f);
        for (uint8_t offset = 0; offset < foamRows; ++offset) {
          const int16_t foamRow = surface + offset;
          if (foamRow >= static_cast<int16_t>(LedConfig::ledsPerBar)) continue;
          CRGB foamColor = CRGB(180, 235, 255);
          foamColor.nscale8_video(static_cast<uint8_t>(80.0f + foam * 150.0f));
          panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(foamRow),
                                       foamColor);
        }
      }
    }
  }
}

void NewMusicPattern::renderElasticSpaceGrid(LedPanel& panel, uint32_t elapsedMs) {
  for (uint8_t strand = 0; strand < 9; ++strand) {
    const float base = 5.0f + strand * 6.0f;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const float x = (static_cast<int8_t>(bar) - 2) * 6.6f;
      const float impact = sinf(elapsedMs * 0.002f - x * 0.18f);
      const float displacement = impact * expf(-(x * x) / 150.0f) * 4.0f;
      const uint8_t hue = static_cast<uint8_t>(
          elasticHue_[strand] + bar * 7U + ((strand % 3U) == 0U ? 24U : 0U));
      drawSpatialPoint(panel, x, base + displacement,
                       hueColor(hue, 65 + strand * 12));
    }
  }
}

void NewMusicPattern::renderBreathing(LedPanel& panel, uint32_t elapsedMs) {
  const uint32_t cycleMs = 3000;
  const uint8_t basePhase = static_cast<uint8_t>((elapsedMs * 255UL) / cycleMs);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t phase = static_cast<uint8_t>(
        basePhase + ((bar == 2 ? 0 : (bar == 1 || bar == 3 ? 18 : 36))));
    const uint8_t envelope = sin8(phase);
    const uint8_t brightness = scaled(envelope, 40, 190);
    panel.fillBar(bar, hueColor(paletteHue_, brightness));
  }
}

void NewMusicPattern::renderColorFlow(LedPanel& panel, uint32_t elapsedMs) {
  const uint8_t drift = static_cast<uint8_t>(elapsedMs / 35U);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const uint8_t hue = static_cast<uint8_t>(
          paletteHue_ + drift + position * 4U + bar * 9U);
      panel.setBarPixel(bar, position, hueColor(hue, 145));
    }
  }
}

void NewMusicPattern::renderCometTrails(LedPanel& panel, uint32_t elapsedMs) {
  const uint16_t travel = 1800;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint8_t headIndex = 0; headIndex < 2; ++headIndex) {
      const uint32_t offset = headIndex * 900UL + bar * 130UL;
      const uint16_t position = static_cast<uint16_t>(
          ((elapsedMs + offset) % travel) * (LedConfig::ledsPerBar - 1) /
          travel);
      for (uint8_t tail = 0; tail < 14; ++tail) {
        int16_t pixel = direction_ == 0 ? position - tail : position + tail;
        if (pixel < 0 || pixel >= static_cast<int16_t>(LedConfig::ledsPerBar)) {
          continue;
        }
        const uint8_t brightness = static_cast<uint8_t>(220U - tail * 12U);
        panel.blendBarPixelByMaximum(
            bar, static_cast<uint16_t>(pixel),
            hueColor(static_cast<uint8_t>(paletteHue_ + headIndex * 25U),
                     brightness));
      }
    }
  }
}

void NewMusicPattern::renderRadiatingSunrise(LedPanel& panel,
                                              uint32_t elapsedMs) {
  const uint32_t cycle = 2800;
  const uint8_t phase = static_cast<uint8_t>((elapsedMs * 255UL) / cycle);
  const uint8_t envelope = sin8(phase);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint16_t delay = (bar == 2 ? 0 : (bar == 1 || bar == 3 ? 70 : 140));
    const uint8_t delayed = sin8(static_cast<uint8_t>(
        ((elapsedMs - min<uint32_t>(elapsedMs, delay)) * 255UL) / cycle));
    const uint16_t barRadius = 8 + (static_cast<uint16_t>(delayed) * 22U) / 255U;
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const uint16_t distance = position > centerPosition
                                    ? position - centerPosition
                                    : centerPosition - position;
      if (distance <= barRadius) {
        const uint8_t brightness = static_cast<uint8_t>(
            210U - (distance * 120U) / (barRadius + 1U));
        panel.setBarPixel(bar, position,
                          hueColor(static_cast<uint8_t>(paletteHue_ + 8),
                                   brightness));
      }
    }
  }
}

void NewMusicPattern::renderScanner(LedPanel& panel, uint32_t elapsedMs) {
  const uint32_t travel = 2200;
  const uint16_t span = 2 * (LedConfig::ledsPerBar - 1);
  const uint16_t phase = static_cast<uint16_t>((elapsedMs * span) / travel) % span;
  const uint16_t position = phase <= LedConfig::ledsPerBar - 1
                                ? phase
                                : span - phase;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const int16_t tilted = static_cast<int16_t>(position) +
                           (static_cast<int16_t>(bar) - 2) * 2;
    for (int16_t offset = -4; offset <= 4; ++offset) {
      const int16_t pixel = tilted + offset;
      if (pixel < 0 || pixel >= static_cast<int16_t>(LedConfig::ledsPerBar)) {
        continue;
      }
      const uint8_t brightness =
          static_cast<uint8_t>(220 - (abs(offset) * 35));
      panel.setBarPixel(bar, static_cast<uint16_t>(pixel),
                        hueColor(paletteHue_, brightness));
    }
  }
}

void NewMusicPattern::renderTwinkle(LedPanel& panel, uint32_t nowMs) {
  if (nowMs - lastStepMs_ >= 180) {
    lastStepMs_ = nowMs;
    for (uint8_t index = 0; index < particleCount; ++index) {
      if (!particleActive_[index]) {
        particleActive_[index] = 1;
        particleBornMs_[index] = nowMs;
        particlePosition_[index] = randomByte(LedConfig::ledsPerBar) +
                                   static_cast<uint16_t>(randomByte(LedConfig::barCount)) *
                                       LedConfig::ledsPerBar;
        particleHue_[index] = static_cast<uint8_t>(paletteHue_ + randomByte(45));
        break;
      }
    }
  }

  for (uint8_t index = 0; index < particleCount; ++index) {
    if (!particleActive_[index]) continue;
    const uint32_t age = nowMs - particleBornMs_[index];
    if (age >= 900) {
      particleActive_[index] = 0;
      continue;
    }
    const uint8_t envelope = age < 180
                                 ? static_cast<uint8_t>((age * 255U) / 180U)
                                 : static_cast<uint8_t>(((900U - age) * 255U) / 720U);
    const uint8_t bar = particlePosition_[index] / LedConfig::ledsPerBar;
    const uint16_t position = particlePosition_[index] % LedConfig::ledsPerBar;
    panel.setBarPixel(bar, position, hueColor(particleHue_[index], envelope));
  }
}

void NewMusicPattern::renderFireEnergy(LedPanel& panel, uint32_t nowMs,
                                        const VisualContext& context) {
  if (nowMs - lastStepMs_ >= FireParameters::frameIntervalMs) {
    const uint8_t steps = static_cast<uint8_t>(min<uint32_t>(
        (nowMs - lastStepMs_) / FireParameters::frameIntervalMs, 4U));
    lastStepMs_ += static_cast<uint32_t>(steps) *
                   FireParameters::frameIntervalMs;

    for (uint8_t step = 0; step < steps; ++step) {
      const uint8_t audioLift = static_cast<uint8_t>(
          constrain(context.audio.level * FireParameters::audioInfluencePercent,
                    0.0f, static_cast<float>(FireParameters::audioInfluencePercent)));
      const int8_t sharedFlicker = static_cast<int8_t>(
          randomByte(FireParameters::flickerIntensity + 1)) -
          FireParameters::flickerIntensity / 2;

      // Cool each cell independently. The later diffusion step softens this
      // into organic flicker instead of synchronized blinking.
      for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
        const uint8_t cooling = randomByte(FireParameters::cooling + 1);
        state_[index] = state_[index] > cooling ? state_[index] - cooling : 0;
      }

      for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
        const uint16_t base = bar * LedConfig::ledsPerBar;
        const uint8_t left = fireBaseHeat_[(bar + LedConfig::barCount - 1) %
                                           LedConfig::barCount];
        const uint8_t right = fireBaseHeat_[(bar + 1) % LedConfig::barCount];
        const uint8_t neighborHeat = static_cast<uint8_t>(
            (static_cast<uint16_t>(left) + right) / 2U);
        const int16_t localVariation = static_cast<int16_t>(
            randomByte(FireParameters::baseVariation + 1)) -
            FireParameters::baseVariation / 2;
        int16_t target = FireParameters::baseHeat + audioLift + sharedFlicker +
                         localVariation;
        target = (target * 3 + neighborHeat) / 4;
        target = constrain(target, 125, 255);
        fireBaseHeat_[bar] = static_cast<uint8_t>(
            (static_cast<uint16_t>(fireBaseHeat_[bar]) * 3U + target) / 4U);

        // Heat rises from row zero. A weighted lower-neighbour average gives
        // each bar curved tongues instead of a flat moving color band.
        for (int16_t position = LedConfig::ledsPerBar - 1; position >= 2;
             --position) {
          const uint8_t lower = state_[base + position - 1];
          const uint8_t lowerLower = state_[base + position - 2];
          state_[base + position] = static_cast<uint8_t>(
              (static_cast<uint16_t>(lower) * 3U + lowerLower) / 4U);
        }
        state_[base + 1] = static_cast<uint8_t>(
            (static_cast<uint16_t>(state_[base]) + state_[base + 1] * 2U) /
            3U);
        state_[base] = fireBaseHeat_[bar];
      }

      // Reuse the existing bounded particle slots for rising embers.
      uint8_t activeSparks = 0;
      for (uint8_t spark = 0; spark < particleCount; ++spark) {
        if (particleActive_[spark]) ++activeSparks;
      }
      if (activeSparks < FireParameters::maxSparks &&
          randomByte(100) < FireParameters::sparkChancePercent) {
        for (uint8_t spark = 0; spark < particleCount; ++spark) {
          if (particleActive_[spark]) continue;
          const uint8_t bar = randomByte(LedConfig::barCount);
          const uint8_t row = static_cast<uint8_t>(
              12U + randomByte(LedConfig::ledsPerBar > 36
                                    ? LedConfig::ledsPerBar - 36
                                    : 1));
          particleActive_[spark] = 1;
          particleBornMs_[spark] = nowMs;
          particlePosition_[spark] =
              static_cast<uint16_t>(bar) * LedConfig::ledsPerBar + row;
          particleHue_[spark] = static_cast<uint8_t>(220U + randomByte(24));
          break;
        }
      }

      for (uint8_t spark = 0; spark < particleCount; ++spark) {
        if (!particleActive_[spark]) continue;
        const uint8_t bar = particlePosition_[spark] / LedConfig::ledsPerBar;
        uint8_t row = particlePosition_[spark] % LedConfig::ledsPerBar;
        if (bar >= LedConfig::barCount || row >= LedConfig::ledsPerBar - 1 ||
            nowMs - particleBornMs_[spark] >= FireParameters::sparkLifetimeMs) {
          particleActive_[spark] = 0;
          continue;
        }
        row = static_cast<uint8_t>(row + 1U + randomByte(2));
        if (row >= LedConfig::ledsPerBar) {
          particleActive_[spark] = 0;
          continue;
        }
        particlePosition_[spark] =
            static_cast<uint16_t>(bar) * LedConfig::ledsPerBar + row;
      }
    }
  }

  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint16_t base = bar * LedConfig::ledsPerBar;
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      CRGB color = fireColor(state_[base + position]);

      // Extend the blue-hot base above row zero so it remains visible behind
      // the panel housing. The blue fades upward into the existing white,
      // yellow, and orange flame instead of occupying the whole lower third.
      if (position < 6U) {
        const uint8_t baseBlend = static_cast<uint8_t>(
            235U - position * 38U);
        color = CRGB::blend(color, CRGB(35, 145, 255), baseBlend);
      }
      panel.setBarPixel(bar, position, color);
    }
  }

  for (uint8_t spark = 0; spark < particleCount; ++spark) {
    if (!particleActive_[spark]) continue;
    const uint32_t age = nowMs - particleBornMs_[spark];
    const uint8_t fade = age < 180U
                             ? static_cast<uint8_t>((age * 255U) / 180U)
                             : static_cast<uint8_t>(
                                   ((FireParameters::sparkLifetimeMs -
                                     min<uint32_t>(age,
                                                  FireParameters::sparkLifetimeMs)) *
                                    255U) /
                                   (FireParameters::sparkLifetimeMs - 180U));
    const uint8_t bar = particlePosition_[spark] / LedConfig::ledsPerBar;
    const uint16_t row = particlePosition_[spark] % LedConfig::ledsPerBar;
    CRGB ember = fireColor(static_cast<uint8_t>(210U -
                                                 min<uint32_t>(age / 8U, 150U)));
    ember.nscale8_video(static_cast<uint8_t>(35U + (fade * 190U) / 255U));
    panel.blendBarPixelByMaximum(bar, row, ember);
  }
}

void NewMusicPattern::renderBarWave(LedPanel& panel, uint32_t elapsedMs) {
  const uint8_t phase = static_cast<uint8_t>(elapsedMs / 12U);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t wave = sin8(static_cast<uint8_t>(phase + bar * 45U));
    panel.fillBar(bar, hueColor(static_cast<uint8_t>(paletteHue_ + bar * 8U),
                                scaled(wave, 25, 190)));
  }
}

void NewMusicPattern::renderFallingBlocks(LedPanel& panel, uint32_t nowMs) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint32_t age = nowMs - blockStartedMs_[bar];
    const uint16_t period = blockPeriodMs_[bar];
    const uint16_t travel = static_cast<uint16_t>(
        (age % period) * (LedConfig::ledsPerBar + blockSize_[bar]) / period);
    // Row zero is the physical bottom of a bar. Start above the visible top
    // and decrease toward row zero so the blocks fall downward.
    const int16_t head = static_cast<int16_t>(LedConfig::ledsPerBar) +
                         blockSize_[bar] - 1 - travel;
    for (uint8_t offset = 0; offset < blockSize_[bar]; ++offset) {
      const int16_t position = head + offset;
      if (position < 0 || position >= static_cast<int16_t>(LedConfig::ledsPerBar)) {
        continue;
      }
      const uint8_t tailFade = static_cast<uint8_t>(offset * 22U);
      const uint8_t brightness = blockBrightness_[bar] > tailFade
                                     ? blockBrightness_[bar] - tailFade
                                     : 20U;
      panel.setBarPixel(
          bar, static_cast<uint16_t>(position),
          hueColor(static_cast<uint8_t>(blockHue_[bar] + offset * 3U),
                   brightness));
    }
  }
}

void NewMusicPattern::renderNegativeSpace(LedPanel& panel, uint32_t elapsedMs) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint16_t travel = negativeSpacePeriodMs_[bar];
    const uint16_t gapCenter = static_cast<uint16_t>(
        ((elapsedMs % travel) * (LedConfig::ledsPerBar - 1)) / travel);
    panel.fillBar(bar, hueColor(paletteHue_, 95));
    const int16_t offset = (static_cast<int16_t>(bar) - 2) * 3;
    for (int16_t gap = -7; gap <= 7; ++gap) {
      const int16_t position = static_cast<int16_t>(gapCenter) + offset + gap;
      if (position >= 0 && position < static_cast<int16_t>(LedConfig::ledsPerBar)) {
        panel.setBarPixel(bar, static_cast<uint16_t>(position), CRGB::Black);
      }
    }
  }
}

void NewMusicPattern::renderOrbit(LedPanel& panel, uint32_t elapsedMs) {
  const uint16_t perimeterLength = LedConfig::ledsPerBar * LedConfig::barCount;
  const uint16_t head = static_cast<uint16_t>((elapsedMs / 18U) % perimeterLength);
  for (uint8_t packet = 0; packet < 2; ++packet) {
    const uint16_t packetHead =
        static_cast<uint16_t>((head + packet * perimeterLength / 2U) % perimeterLength);
    for (uint8_t tail = 0; tail < 18; ++tail) {
      const uint16_t path = static_cast<uint16_t>(
          (packetHead + perimeterLength - tail) % perimeterLength);
      drawPerimeterPixel(panel, path,
                         hueColor(static_cast<uint8_t>(paletteHue_ + packet * 35U),
                                  static_cast<uint8_t>(210 - tail * 10U)));
    }
  }
}

void NewMusicPattern::renderInterferenceLattice(LedPanel& panel,
                                                uint32_t elapsedMs) {
  const uint8_t phaseA = static_cast<uint8_t>(elapsedMs / 16U);
  const uint8_t phaseB = static_cast<uint8_t>(elapsedMs / 29U);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const uint8_t waveA = sin8(static_cast<uint8_t>(position * 8U + phaseA + bar * 12U));
      const uint8_t waveB = sin8(static_cast<uint8_t>(position * 15U - phaseB + bar * 7U));
      const uint8_t combined = static_cast<uint8_t>(
          (static_cast<uint16_t>(waveA) + waveB) / 2U);
      panel.setBarPixel(bar, position,
                        hueColor(static_cast<uint8_t>(paletteHue_ + combined / 5U),
                                 scaled(combined, 20, 185)));
    }
  }
}

void NewMusicPattern::renderMosaicMorph(LedPanel& panel, uint32_t elapsedMs) {
  constexpr uint8_t tileHeight = 6;
  const uint8_t blend = sin8(static_cast<uint8_t>(elapsedMs / 18U));
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint8_t tile = 0; tile < LedConfig::ledsPerBar / tileHeight; ++tile) {
      const uint8_t tileIndex = bar * (LedConfig::ledsPerBar / tileHeight) + tile;
      const uint8_t firstHue = state_[tileIndex];
      // Keep the morph smooth, but make the two ends of each tile visibly
      // distinct instead of blending between neighboring hues.
      const uint8_t secondHue = static_cast<uint8_t>(firstHue + 96U);
      const CRGB first = hueColor(firstHue, 100);
      const CRGB second = hueColor(secondHue, 210);
      const CRGB color = CRGB::blend(first, second, blend);
      drawBarRange(panel, bar, tile * tileHeight,
                   static_cast<uint16_t>(tile * tileHeight + tileHeight), color);
    }
  }
}

uint32_t NewMusicPattern::nextRandom() {
  randomState_ = randomState_ * 1664525UL + 1013904223UL;
  return randomState_;
}

uint8_t NewMusicPattern::randomByte(uint8_t limit) {
  if (limit == 0) return 0;
  return static_cast<uint8_t>(nextRandom() % limit);
}

CRGB NewMusicPattern::hueColor(uint8_t hue, uint8_t brightness) const {
  CRGB color;
  hsv2rgb_rainbow(CHSV(hue, 255, brightness), color);
  return color;
}

void NewMusicPattern::drawSpatialPoint(LedPanel& panel, float x, float y,
                                       const CRGB& color) {
  const int16_t centerRow = static_cast<int16_t>(lroundf(y));
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = (static_cast<int8_t>(bar) - 2) * 6.6f;
    const float horizontalDistance = fabsf(x - barX);
    if (horizontalDistance > 7.5f) continue;
    const uint8_t horizontalWeight = static_cast<uint8_t>(
        constrain(255.0f - horizontalDistance * 30.0f, 20.0f, 255.0f));
    for (int8_t offset = -1; offset <= 1; ++offset) {
      const int16_t row = centerRow + offset;
      if (row < 0 || row >= static_cast<int16_t>(LedConfig::ledsPerBar)) {
        continue;
      }
      const uint8_t verticalWeight = offset == 0 ? 255 : 120;
      CRGB weighted = color;
      weighted.nscale8_video(
          static_cast<uint8_t>((static_cast<uint16_t>(horizontalWeight) *
                                verticalWeight) /
                               255U));
      panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(row), weighted);
    }
  }
}

void NewMusicPattern::drawBarRange(LedPanel& panel, uint8_t bar,
                                   uint16_t first, uint16_t last,
                                   const CRGB& color) {
  if (first >= LedConfig::ledsPerBar) return;
  if (last > LedConfig::ledsPerBar) last = LedConfig::ledsPerBar;
  for (uint16_t position = first; position < last; ++position) {
    panel.setBarPixel(bar, position, color);
  }
}

void NewMusicPattern::drawPerimeterPixel(LedPanel& panel, uint16_t index,
                                          const CRGB& color) {
  const uint8_t bar = index / LedConfig::ledsPerBar;
  const uint16_t position = index % LedConfig::ledsPerBar;
  if (bar < LedConfig::barCount) panel.blendBarPixelByMaximum(bar, position, color);
}
