#include "apps/pattern_preview/new_music_patterns.h"

#include <FastLED.h>
#include <math.h>

#include "config/led_config.h"

namespace {
constexpr uint8_t allBars = (1U << LedConfig::barCount) - 1U;
constexpr uint16_t centerPosition = (LedConfig::ledsPerBar - 1) / 2;

const char* const patternNames[newMusicPatternCount] = {
    "21 Double Helix",       "22 Gyroscope",            "23 Warp Tunnel",
    "24 Bouncing Orb",       "25 Rotating Pinwheel",    "26 Terrain Flyover",
    "27 Eclipse",            "28 Elastic Space Grid",   "29 Hyperspace Parallax",
    "30 Hourglass Vortex",   "05 Breathing",            "06 Color Flow",
    "07 Comet Trails",       "08 Radiating Sunrise",    "09 Scanner",
    "10 Twinkle",            "11 Fire / Energy",        "12 Audio Echo",
    "13 Bar Wave",           "14 Split Horizon",        "15 Falling Blocks",
    "16 Negative Space",     "17 Orbit",                "18 Audio History Ribbon",
    "19 Interference Lattice", "20 Mosaic Morph",
};

uint8_t scaled(uint8_t value, uint8_t low, uint8_t high) {
  return static_cast<uint8_t>(low +
                              (static_cast<uint16_t>(value) * (high - low)) /
                                  255U);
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
  randomState_ = 0x13579BDFU + static_cast<uint8_t>(id_) * 7919U;
  paletteHue_ = static_cast<uint8_t>(90 + randomByte(120));
  direction_ = randomByte(2);
  historyHead_ = 0;

  for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
    state_[index] = 0;
  }
  for (uint8_t index = 0; index < historyCount; ++index) history_[index] = 0;
  for (uint8_t index = 0; index < particleCount; ++index) {
    particleBornMs_[index] = 0;
    particlePosition_[index] = 0;
    particleHue_[index] = 0;
    particleActive_[index] = 0;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    blockStartedMs_[bar] = context.nowMs + bar * 250U;
    blockSize_[bar] = static_cast<uint8_t>(3 + randomByte(6));
    blockHue_[bar] = static_cast<uint8_t>(paletteHue_ + bar * 18U);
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
    case NewMusicPatternId::TerrainFlyover:
      renderTerrainFlyover(panel, elapsedMs);
      break;
    case NewMusicPatternId::Eclipse:
      renderEclipse(panel, elapsedMs, context);
      break;
    case NewMusicPatternId::ElasticSpaceGrid:
      renderElasticSpaceGrid(panel, elapsedMs);
      break;
    case NewMusicPatternId::HyperspaceParallax:
      renderHyperspaceParallax(panel, elapsedMs);
      break;
    case NewMusicPatternId::HourglassVortex:
      renderHourglassVortex(panel, elapsedMs);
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
      renderFireEnergy(panel, context.nowMs);
      break;
    case NewMusicPatternId::AudioEcho:
      renderAudioEcho(panel, context.nowMs, context);
      break;
    case NewMusicPatternId::BarWave:
      renderBarWave(panel, elapsedMs);
      break;
    case NewMusicPatternId::SplitHorizon:
      renderSplitHorizon(panel, elapsedMs, context);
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
    case NewMusicPatternId::AudioHistoryRibbon:
      renderAudioHistoryRibbon(panel, context.nowMs, context);
      break;
    case NewMusicPatternId::InterferenceLattice:
      renderInterferenceLattice(panel, elapsedMs);
      break;
    case NewMusicPatternId::MosaicMorph:
      renderMosaicMorph(panel, elapsedMs);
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

void NewMusicPattern::renderTerrainFlyover(LedPanel& panel, uint32_t elapsedMs) {
  for (int8_t layer = 4; layer >= 0; --layer) {
    const float travel = elapsedMs * 0.002f + layer * 1.35f;
    const uint8_t hue = static_cast<uint8_t>(paletteHue_ + layer * 12U);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const float ridge = sinf(travel + bar * 0.85f) * 4.0f +
                          sinf(travel * 0.47f + bar * 1.7f) * 2.0f;
      const int16_t horizon = 34 + layer * 4 + static_cast<int16_t>(ridge);
      const uint8_t brightness = static_cast<uint8_t>(40 + (4 - layer) * 25);
      if (horizon < static_cast<int16_t>(LedConfig::ledsPerBar)) {
        drawBarRange(panel, bar, static_cast<uint16_t>(max<int16_t>(0, horizon)),
                     LedConfig::ledsPerBar, hueColor(hue, brightness));
      }
    }
  }
}

void NewMusicPattern::renderEclipse(LedPanel& panel, uint32_t elapsedMs,
                                     const VisualContext& context) {
  // Reuse the eclipse's broad, focal rendering style as an eye: a bright
  // almond-shaped sclera with an iris and pupil that smoothly look around.
  const float eyeX = 0.0f;
  const float eyeY = 29.5f;
  const float eyeHalfWidth = 15.0f;
  const float eyeHalfHeight = 16.0f;
  const float lookPhase = elapsedMs * 0.00072f;
  const float irisX = eyeX + sinf(lookPhase * 0.73f) * 5.0f;
  const float irisY = eyeY + sinf(lookPhase * 1.11f + 1.0f) * 5.5f;
  const float audioBoost = context.audio.level * 40.0f;

  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = (static_cast<int8_t>(bar) - 2) * 6.6f;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float y = static_cast<float>(row);
      const float normalizedX = (x - eyeX) / eyeHalfWidth;
      if (fabsf(normalizedX) > 1.0f) continue;
      const float verticalLimit =
          eyeHalfHeight * sqrtf(1.0f - normalizedX * normalizedX);
      const float verticalDistance = fabsf(y - eyeY);
      if (verticalDistance > verticalLimit) continue;

      const float edgeFactor = 1.0f - verticalDistance / verticalLimit;
      const uint8_t brightness = static_cast<uint8_t>(
          constrain(95.0f + edgeFactor * 105.0f + audioBoost, 20.0f, 220.0f));
      CRGB sclera(255, 245, 215);
      sclera.nscale8_video(brightness);

      const float irisDx = x - irisX;
      const float irisDy = y - irisY;
      const float irisDistance = sqrtf(irisDx * irisDx + irisDy * irisDy);
      if (irisDistance < 5.8f) {
        const float pupilDx = x - (irisX + 0.6f);
        const float pupilDy = y - (irisY - 0.5f);
        const float pupilDistance = sqrtf(pupilDx * pupilDx + pupilDy * pupilDy);
        if (pupilDistance < 2.5f) {
          panel.setBarPixel(bar, row, CRGB(8, 8, 12));
        } else {
          panel.setBarPixel(
              bar, row,
              hueColor(static_cast<uint8_t>(paletteHue_ + 125), 215));
        }
      } else {
        panel.setBarPixel(bar, row, sclera);
      }
    }
  }

  // A small catchlight keeps the pupil readable while it moves.
  drawSpatialPoint(panel, irisX - 1.2f, irisY - 1.4f, CRGB(255, 255, 255));
}

void NewMusicPattern::renderElasticSpaceGrid(LedPanel& panel, uint32_t elapsedMs) {
  for (uint8_t strand = 0; strand < 9; ++strand) {
    const float base = 5.0f + strand * 6.0f;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const float x = (static_cast<int8_t>(bar) - 2) * 6.6f;
      const float impact = sinf(elapsedMs * 0.002f - x * 0.18f);
      const float displacement = impact * expf(-(x * x) / 150.0f) * 4.0f;
      drawSpatialPoint(panel, x, base + displacement,
                       hueColor(static_cast<uint8_t>(paletteHue_ + strand * 5U),
                                65 + strand * 12));
    }
  }
}

void NewMusicPattern::renderHyperspaceParallax(LedPanel& panel,
                                                uint32_t elapsedMs) {
  for (uint8_t star = 0; star < 12; ++star) {
    const float progress = fmodf(elapsedMs * 0.00022f + star * 0.083f, 1.0f);
    const float depth = 0.16f + progress * 1.25f;
    const float worldX = (static_cast<int16_t>((star * 47U) % 19U) - 9) * 2.0f;
    const float worldY = (static_cast<int16_t>((star * 31U) % 23U) - 11) * 2.0f;
    const float x = worldX * depth;
    const float y = 29.5f + worldY * depth;
    const uint8_t brightness = static_cast<uint8_t>(35 + progress * 190.0f);
    drawSpatialPoint(panel, x, y,
                     hueColor(static_cast<uint8_t>(paletteHue_ + star * 7U),
                              brightness));
    if (progress > 0.25f) {
      drawSpatialPoint(panel, x * 0.92f, 29.5f + (y - 29.5f) * 0.92f,
                       hueColor(static_cast<uint8_t>(paletteHue_ + star * 7U),
                                brightness / 3));
    }
  }
}

void NewMusicPattern::renderHourglassVortex(LedPanel& panel, uint32_t elapsedMs) {
  for (uint8_t particle = 0; particle < 18; ++particle) {
    const float phase = fmodf(elapsedMs * 0.0008f + particle * 0.055f, 1.0f);
    const float y = phase * 59.0f;
    const float normalized = fabsf(y - 29.5f) / 29.5f;
    const float radius = 1.8f + normalized * 9.5f;
    const float angle = elapsedMs * 0.002f + particle * 0.75f + normalized * 4.0f;
    const float x = cosf(angle) * radius;
    const uint8_t brightness = static_cast<uint8_t>(75 + normalized * 130.0f);
    drawSpatialPoint(panel, x, y,
                     hueColor(static_cast<uint8_t>(paletteHue_ + particle * 4U),
                              brightness));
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

void NewMusicPattern::renderFireEnergy(LedPanel& panel, uint32_t nowMs) {
  if (nowMs - lastStepMs_ >= 40) {
    lastStepMs_ = nowMs;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const uint16_t base = bar * LedConfig::ledsPerBar;
      for (int16_t position = LedConfig::ledsPerBar - 1; position >= 1;
           --position) {
        const uint8_t below = state_[base + position - 1];
        const uint8_t current = state_[base + position];
        state_[base + position] =
            below > current ? below - 1 : current > 2 ? current - 2 : 0;
      }
      state_[base] = static_cast<uint8_t>(170 + randomByte(86));
    }
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint16_t base = bar * LedConfig::ledsPerBar;
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const uint8_t heat = state_[base + position];
      panel.setBarPixel(bar, position,
                        hueColor(static_cast<uint8_t>(paletteHue_ - heat / 3),
                                 scaled(heat, 15, 220)));
    }
  }
}

void NewMusicPattern::renderAudioEcho(LedPanel& panel, uint32_t nowMs,
                                       const VisualContext& context) {
  if (nowMs - lastStepMs_ >= 20) {
    const uint8_t steps = static_cast<uint8_t>((nowMs - lastStepMs_) / 20U);
    lastStepMs_ += static_cast<uint32_t>(steps) * 20U;
    historyHead_ = static_cast<uint8_t>((historyHead_ + steps) % historyCount);
    history_[historyHead_] = static_cast<uint8_t>(constrain(
        static_cast<int>(context.audio.level * 255.0f), 0, 255));
  }
  const uint8_t levels[] = {historyValue(0), historyValue(5), historyValue(10)};
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t level = levels[bar == 2 ? 0 : (bar == 1 || bar == 3 ? 1 : 2)];
    const uint16_t height = (static_cast<uint16_t>(level) * LedConfig::ledsPerBar) / 255U;
    drawBarRange(panel, bar, 0, height, hueColor(paletteHue_, 190));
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

void NewMusicPattern::renderSplitHorizon(LedPanel& panel, uint32_t elapsedMs,
                                          const VisualContext& context) {
  const int16_t audioShift = static_cast<int16_t>(context.audio.level * 10.0f);
  const int16_t waveShift =
      (static_cast<int16_t>(sin8(elapsedMs / 35U)) - 128) / 10;
  const int16_t unclampedHorizon = 30 + waveShift + audioShift;
  const int16_t horizon = unclampedHorizon < 10
                              ? 10
                              : unclampedHorizon > 50 ? 50 : unclampedHorizon;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      const bool upper = position > static_cast<uint16_t>(horizon + 3);
      const bool lower = position + 3 < static_cast<uint16_t>(horizon);
      const uint8_t blend = lower || upper ? 0 : 128;
      CRGB color = upper ? hueColor(paletteHue_, 130)
                         : hueColor(static_cast<uint8_t>(paletteHue_ + 105), 130);
      if (blend != 0) color = CRGB::blend(color, CRGB::White, blend);
      panel.setBarPixel(bar, position, color);
    }
  }
}

void NewMusicPattern::renderFallingBlocks(LedPanel& panel, uint32_t nowMs) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint32_t age = nowMs - blockStartedMs_[bar];
    const uint16_t position = static_cast<uint16_t>(
        (age % 1800U) * (LedConfig::ledsPerBar + blockSize_[bar]) / 1800U);
    for (uint8_t offset = 0; offset < blockSize_[bar]; ++offset) {
      if (position < offset || position - offset >= LedConfig::ledsPerBar) continue;
      panel.setBarPixel(bar, position - offset,
                        hueColor(blockHue_[bar], 180));
    }
  }
}

void NewMusicPattern::renderNegativeSpace(LedPanel& panel, uint32_t elapsedMs) {
  const uint16_t travel = 3600;
  const uint16_t gapCenter = static_cast<uint16_t>(
      ((elapsedMs % travel) * (LedConfig::ledsPerBar - 1)) / travel);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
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

void NewMusicPattern::renderAudioHistoryRibbon(LedPanel& panel, uint32_t nowMs,
                                                const VisualContext& context) {
  if (nowMs - lastStepMs_ >= 60) {
    const uint8_t steps = static_cast<uint8_t>((nowMs - lastStepMs_) / 60U);
    lastStepMs_ += static_cast<uint32_t>(steps) * 60U;
    historyHead_ = static_cast<uint8_t>((historyHead_ + steps) % historyCount);
    history_[historyHead_] = static_cast<uint8_t>(constrain(
        static_cast<int>(context.audio.level * 255.0f), 0, 255));
  }
  for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
    const uint8_t level = history_[(historyHead_ + historyCount - position) % historyCount];
    const uint8_t litBars = static_cast<uint8_t>(1 + (level * 4U) / 256U);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      if (bar < litBars || bar == 2) {
        panel.setBarPixel(bar, position,
                          hueColor(static_cast<uint8_t>(paletteHue_ + level / 3U),
                                   scaled(level, 25, 200)));
      }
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
      const uint8_t secondHue = static_cast<uint8_t>(firstHue + 45U);
      const CRGB first = hueColor(firstHue, 120);
      const CRGB second = hueColor(secondHue, 120);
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

uint8_t NewMusicPattern::historyValue(uint8_t delay) const {
  return history_[(historyHead_ + historyCount - delay) % historyCount];
}
