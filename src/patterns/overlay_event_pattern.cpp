#include "patterns/overlay_event_pattern.h"

#include <Arduino.h>
#include <math.h>

#include "config/led_config.h"

namespace {
constexpr float pi = 3.14159265f;
constexpr float panelWidthIn = 17.0f;
constexpr float panelHeightIn = 38.0f;
constexpr float barPitchIn = 4.25f;
constexpr float ledPitchIn = 38.0f / 59.0f;

enum : uint8_t {
  colorModeClassic = 0,
  colorModeSolid,
  colorModeCoreEdge,
  colorModeSymmetric,
  colorModeGradient,
  colorModePearlescent,
};

const char* const names[overlayEventPatternCount] = {
    "01 White Curtain Wipe", "02 Blackout Shock",   "03 Color Takeover",
    "04 Closing Shutter",    "05 Contrast Inversion", "06 White Scan Beam",
    "07 Center-Out Flood",   "08 Color Slam",       "09 Bar Lockdown",
    "10 Monochrome Freeze",  "11 Impact Cross",     "12 Spotlight Sweep",
    "13 Guillotine",          "14 Energy Clamp",     "15 Power Surge",
};

constexpr CRGB black = CRGB(0, 0, 0);

// Saturated families make the selected colors unambiguous on the hardware.
// Each event takes all three colors from one family, then shuffles their roles
// as body, secondary, and highlight so the result stays coherent but varies.
constexpr CRGB paletteFamilies[6][3] = {
    {CRGB(0, 80, 255), CRGB(0, 220, 255), CRGB(0, 255, 220)},    // Glacial
    {CRGB(110, 0, 255), CRGB(210, 0, 255), CRGB(255, 0, 190)},  // Celestial
    {CRGB(255, 35, 0), CRGB(255, 110, 0), CRGB(255, 210, 0)},   // Ember
    {CRGB(255, 0, 100), CRGB(180, 0, 255), CRGB(255, 0, 220)},  // Pearlescent
    {CRGB(0, 255, 40), CRGB(0, 255, 180), CRGB(0, 160, 255)},   // Aurora
    {CRGB(255, 0, 0), CRGB(255, 60, 0), CRGB(255, 170, 0)},     // Solar
};

constexpr uint8_t modeWeights[6] = {15, 25, 25, 15, 15, 5};

uint8_t chooseMode(const uint8_t* modes, uint8_t count) {
  uint16_t total = 0;
  for (uint8_t i = 0; i < count; ++i) total += modeWeights[modes[i]];
  uint16_t roll = static_cast<uint16_t>(random(total));
  for (uint8_t i = 0; i < count; ++i) {
    const uint8_t weight = modeWeights[modes[i]];
    if (roll < weight) return modes[i];
    roll -= weight;
  }
  return modes[count - 1];
}

uint16_t physicalIndex(uint8_t bar, uint16_t row) {
  const uint16_t mapped = LedConfig::reversedBars[bar]
      ? LedConfig::ledsPerBar - 1U - row : row;
  return static_cast<uint16_t>(bar) * LedConfig::ledsPerBar + mapped;
}

int16_t clampRow(int16_t row) {
  return row < 0 ? 0 : row >= LedConfig::ledsPerBar
      ? static_cast<int16_t>(LedConfig::ledsPerBar - 1U) : row;
}

uint8_t clampBar(uint8_t bar) {
  return bar >= LedConfig::barCount ? LedConfig::barCount - 1U : bar;
}

CRGB softenPaletteColor(const CRGB& color) {
  // Desaturate toward neutral gray rather than white. A modest 18% mix keeps
  // the hue and brightness visible without making the palette look pastel.
  constexpr uint8_t grayMix = 46;
  const uint8_t gray = static_cast<uint8_t>(
      (77U * color.r + 150U * color.g + 29U * color.b) >> 8);
  return CRGB(
      static_cast<uint8_t>((static_cast<uint16_t>(color.r) * (255U - grayMix) +
                            static_cast<uint16_t>(gray) * grayMix + 127U) / 255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.g) * (255U - grayMix) +
                            static_cast<uint16_t>(gray) * grayMix + 127U) / 255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.b) * (255U - grayMix) +
                            static_cast<uint16_t>(gray) * grayMix + 127U) / 255U));
}

float clampUnit(float value) {
  return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}
}  // namespace

const char* overlayEventPatternName(OverlayEventPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  return index < overlayEventPatternCount ? names[index] : "Unknown overlay";
}

void OverlayEventPattern::chooseColors() {
  const uint8_t family = static_cast<uint8_t>(random(6));
  const uint8_t first = static_cast<uint8_t>(random(3));
  uint8_t second = static_cast<uint8_t>(random(2));
  if (second >= first) ++second;
  const uint8_t third = static_cast<uint8_t>(3U - first - second);
  colorA_ = softenPaletteColor(paletteFamilies[family][first]);
  colorB_ = softenPaletteColor(paletteFamilies[family][second]);
  colorC_ = softenPaletteColor(paletteFamilies[family][third]);

  static constexpr uint8_t curtainModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge,
      colorModeGradient, colorModePearlescent};
  static constexpr uint8_t simpleModes[] = {colorModeClassic, colorModeSolid};
  static constexpr uint8_t shutterModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge, colorModeSymmetric};
  static constexpr uint8_t scanModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge, colorModeGradient};
  static constexpr uint8_t floodModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge,
      colorModeGradient, colorModePearlescent};
  static constexpr uint8_t lockdownModes[] = {
      colorModeClassic, colorModeSolid, colorModeSymmetric,
      colorModePearlescent};
  static constexpr uint8_t impactModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge};
  static constexpr uint8_t spotlightModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge, colorModeGradient};
  static constexpr uint8_t guillotineModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge};
  static constexpr uint8_t energyModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge};
  static constexpr uint8_t surgeModes[] = {
      colorModeClassic, colorModeSolid, colorModeCoreEdge,
      colorModeGradient, colorModeSymmetric};

  switch (id_) {
    case OverlayEventPatternId::WhiteCurtainWipe:
      colorMode_ = chooseMode(curtainModes, sizeof(curtainModes));
      break;
    case OverlayEventPatternId::BlackoutShock:
    case OverlayEventPatternId::ColorTakeover:
    case OverlayEventPatternId::ContrastInversion:
    case OverlayEventPatternId::ColorSlam:
    case OverlayEventPatternId::MonochromeFreeze:
      colorMode_ = chooseMode(simpleModes, sizeof(simpleModes));
      break;
    case OverlayEventPatternId::ClosingShutter:
      colorMode_ = chooseMode(shutterModes, sizeof(shutterModes));
      break;
    case OverlayEventPatternId::WhiteScanBeam:
      colorMode_ = chooseMode(scanModes, sizeof(scanModes));
      break;
    case OverlayEventPatternId::CenterOutFlood:
      colorMode_ = chooseMode(floodModes, sizeof(floodModes));
      break;
    case OverlayEventPatternId::BarLockdown:
      colorMode_ = chooseMode(lockdownModes, sizeof(lockdownModes));
      break;
    case OverlayEventPatternId::ImpactCross:
      colorMode_ = chooseMode(impactModes, sizeof(impactModes));
      break;
    case OverlayEventPatternId::SpotlightSweep:
      colorMode_ = chooseMode(spotlightModes, sizeof(spotlightModes));
      break;
    case OverlayEventPatternId::Guillotine:
      colorMode_ = chooseMode(guillotineModes, sizeof(guillotineModes));
      break;
    case OverlayEventPatternId::EnergyClamp:
      colorMode_ = chooseMode(energyModes, sizeof(energyModes));
      break;
    case OverlayEventPatternId::PowerSurge:
      colorMode_ = chooseMode(surgeModes, sizeof(surgeModes));
      break;
    case OverlayEventPatternId::Count:
      colorMode_ = colorModeClassic;
      break;
  }
}

void OverlayEventPattern::begin(LedPanel&, const VisualContext&) {
  active_ = false;
  cooldownUntilMs_ = 0;
  durationMs_ = 1000;
}

bool OverlayEventPattern::update(LedPanel& panel,
                                 const VisualContext& context) {
  if (!active_) return false;
  const uint32_t elapsed = context.nowMs - startedMs_;
  if (elapsed >= durationMs_) {
    active_ = false;
    cooldownUntilMs_ = context.nowMs + retriggerDeadTimeMs;
    return true;
  }
  render(panel, elapsed);
  return false;
}

bool OverlayEventPattern::trigger(LedPanel& panel,
                                  const VisualContext& context,
                                  OverlayEventPatternId id) {
  if (!ready(context.nowMs)) return false;

  id_ = id;
  startedMs_ = context.nowMs;
  active_ = true;

  switch (id_) {
    case OverlayEventPatternId::WhiteCurtainWipe: durationMs_ = 1100; break;
    case OverlayEventPatternId::BlackoutShock: durationMs_ = 900; break;
    case OverlayEventPatternId::ColorTakeover: durationMs_ = 1350; break;
    case OverlayEventPatternId::ClosingShutter: durationMs_ = 1200; break;
    case OverlayEventPatternId::ContrastInversion: durationMs_ = 950; break;
    case OverlayEventPatternId::WhiteScanBeam: durationMs_ = 1100; break;
    case OverlayEventPatternId::CenterOutFlood: durationMs_ = 1400; break;
    case OverlayEventPatternId::ColorSlam: durationMs_ = 1450; break;
    case OverlayEventPatternId::BarLockdown: durationMs_ = 1450; break;
    case OverlayEventPatternId::MonochromeFreeze: durationMs_ = 1900; break;
    case OverlayEventPatternId::ImpactCross: durationMs_ = 1000; break;
    case OverlayEventPatternId::SpotlightSweep: durationMs_ = 1350; break;
    case OverlayEventPatternId::Guillotine: durationMs_ = 1150; break;
    case OverlayEventPatternId::EnergyClamp: durationMs_ = 1500; break;
    case OverlayEventPatternId::PowerSurge: durationMs_ = 1500; break;
    case OverlayEventPatternId::Count:
      active_ = false;
      return false;
  }

  chooseColors();

  // Freeze captures the live base, never the composed output. The base is
  // already up to date when App 1/App 2 accepts a trigger.
  if (id_ == OverlayEventPatternId::MonochromeFreeze) {
    for (uint16_t index = 0; index < LedConfig::ledCount; ++index) {
      const CRGB base = panel.physicalLed(index);
      snapshot_[index] = static_cast<uint8_t>(
          (77U * base.r + 150U * base.g + 29U * base.b) >> 8);
    }
  }
  return true;
}

void OverlayEventPattern::cancel() {
  active_ = false;
  cooldownUntilMs_ = 0;
}
bool OverlayEventPattern::active() const { return active_; }
bool OverlayEventPattern::ready(uint32_t nowMs) const {
  return !active_ && static_cast<int32_t>(nowMs - cooldownUntilMs_) >= 0;
}
OverlayEventPatternId OverlayEventPattern::activeId() const { return id_; }

void OverlayEventPattern::render(LedPanel& panel, uint32_t elapsedMs) {
  switch (id_) {
    case OverlayEventPatternId::WhiteCurtainWipe: renderCurtain(panel, elapsedMs); break;
    case OverlayEventPatternId::BlackoutShock: renderBlackout(panel, elapsedMs); break;
    case OverlayEventPatternId::ColorTakeover: renderTakeover(panel, elapsedMs); break;
    case OverlayEventPatternId::ClosingShutter: renderShutter(panel, elapsedMs); break;
    case OverlayEventPatternId::ContrastInversion: renderInversion(panel, elapsedMs); break;
    case OverlayEventPatternId::WhiteScanBeam: renderScanBeam(panel, elapsedMs); break;
    case OverlayEventPatternId::CenterOutFlood: renderFlood(panel, elapsedMs); break;
    case OverlayEventPatternId::ColorSlam: renderColorSlam(panel, elapsedMs); break;
    case OverlayEventPatternId::BarLockdown: renderLockdown(panel, elapsedMs); break;
    case OverlayEventPatternId::MonochromeFreeze: renderFreeze(panel, elapsedMs); break;
    case OverlayEventPatternId::ImpactCross: renderImpactCross(panel, elapsedMs); break;
    case OverlayEventPatternId::SpotlightSweep: renderSpotlight(panel, elapsedMs); break;
    case OverlayEventPatternId::Guillotine: renderGuillotine(panel, elapsedMs); break;
    case OverlayEventPatternId::EnergyClamp: renderEnergyClamp(panel, elapsedMs); break;
    case OverlayEventPatternId::PowerSurge: renderPowerSurge(panel, elapsedMs); break;
    case OverlayEventPatternId::Count: break;
  }
}

void OverlayEventPattern::claim(LedPanel& panel, uint8_t bar, int16_t row,
                                const CRGB& color) {
  if (bar >= LedConfig::barCount || row < 0 || row >= LedConfig::ledsPerBar) return;
  panel.claimEventBarPixel(bar, static_cast<uint16_t>(row), color);
}

void OverlayEventPattern::claimRows(LedPanel& panel, int16_t first,
                                    int16_t last, const CRGB& color) {
  if (first > last || last < 0 || first >= LedConfig::ledsPerBar) return;
  first = max<int16_t>(0, first);
  last = min<int16_t>(LedConfig::ledsPerBar - 1, last);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (int16_t row = first; row <= last; ++row) claim(panel, bar, row, color);
  }
}

void OverlayEventPattern::claimBars(LedPanel& panel, uint8_t firstBar,
                                    uint8_t lastBar, const CRGB& color) {
  if (firstBar > lastBar || firstBar >= LedConfig::barCount) return;
  lastBar = clampBar(lastBar);
  for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      claim(panel, bar, row, color);
    }
  }
}

void OverlayEventPattern::claimAll(LedPanel& panel, const CRGB& color) {
  panel.claimEventAll(color);
}

void OverlayEventPattern::claimShutterRows(LedPanel& panel, int16_t first,
                                            int16_t last, bool fromBottom) {
  const int16_t count = last - first + 1;
  const int16_t edge = max<int16_t>(1, count / 5);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (int16_t row = first; row <= last; ++row) {
      CRGB color = solidColor();
      if (colorMode_ == colorModeSymmetric) {
        color = lockdownColor(bar);
      } else if (colorMode_ == colorModeCoreEdge) {
        const int16_t distance = fromBottom ? last - row : row - first;
        color = distance < edge ? colorA_ : highlightColor();
      }
      claim(panel, bar, row, color);
    }
  }
}

CRGB OverlayEventPattern::solidColor() const {
  return colorA_;
}

CRGB OverlayEventPattern::highlightColor() const {
  return colorC_;
}

CRGB OverlayEventPattern::scaleColor(const CRGB& color, uint8_t amount) const {
  return CRGB(
      static_cast<uint8_t>((static_cast<uint16_t>(color.r) * amount + 127U) / 255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.g) * amount + 127U) / 255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.b) * amount + 127U) / 255U));
}

CRGB OverlayEventPattern::blendColor(const CRGB& first, const CRGB& second,
                                     uint8_t amount) const {
  return CRGB(lerpByte(first.r, second.r, amount / 255.0f),
              lerpByte(first.g, second.g, amount / 255.0f),
              lerpByte(first.b, second.b, amount / 255.0f));
}

CRGB OverlayEventPattern::diskColor(float normalizedRadius) const {
  normalizedRadius = clampUnit(normalizedRadius);
  if (colorMode_ == colorModeClassic) return colorA_;
  if (colorMode_ == colorModeSolid) return colorA_;
  if (colorMode_ == colorModeCoreEdge) {
    return normalizedRadius <= 0.65f ? highlightColor() : colorA_;
  }
  if (colorMode_ == colorModeGradient) {
    return blendColor(highlightColor(), colorA_,
                      static_cast<uint8_t>(normalizedRadius * 255.0f + 0.5f));
  }
  if (normalizedRadius <= 0.60f) return highlightColor();
  return normalizedRadius <= 0.85f ? colorA_ : colorB_;
}

CRGB OverlayEventPattern::scanTrailColor(int16_t lead, int16_t row) const {
  if (colorMode_ == colorModeClassic) return colorA_;
  if (colorMode_ != colorModeGradient) return colorA_;
  const uint8_t amount = static_cast<uint8_t>(
      (static_cast<uint16_t>(row - (lead - 13)) * 255U) / 5U);
  return blendColor(colorA_, highlightColor(), amount);
}

CRGB OverlayEventPattern::lockdownColor(uint8_t bar) const {
  if (colorMode_ == colorModeClassic) return colorA_;
  if (colorMode_ == colorModeSolid) return colorA_;
  if (colorMode_ == colorModeSymmetric || colorMode_ == colorModePearlescent) {
    return bar == 2 ? highlightColor()
                    : (bar == 0 || bar == 4 ? colorB_ : colorA_);
  }
  return colorA_;
}

CRGB OverlayEventPattern::powerTrailColor(uint8_t bar, int16_t head,
                                          int16_t row) const {
  if (colorMode_ == colorModeClassic) return colorA_;
  if (colorMode_ == colorModeSolid || colorMode_ == colorModeCoreEdge) {
    return colorA_;
  }
  if (colorMode_ == colorModeSymmetric) {
    return bar == 0 || bar == 4 ? colorB_ : colorA_;
  }
  const int16_t distance = head - row;
  const uint8_t amount = static_cast<uint8_t>(
      clampUnit(static_cast<float>(distance - 6) / 11.0f) * 255.0f + 0.5f);
  return blendColor(colorA_, colorB_, amount);
}

CRGB OverlayEventPattern::powerHeadColor() const {
  return colorMode_ == colorModeSolid ? colorA_ : highlightColor();
}

void OverlayEventPattern::claimDisk(LedPanel& panel, float centerX,
                                    float centerY, float radius,
                                    const CRGB& color) {
  const float radiusSquared = radius * radius;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = static_cast<float>(bar) * barPitchIn;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float y = static_cast<float>(row) * ledPitchIn;
      const float dx = x - centerX;
      const float dy = y - centerY;
      if (dx * dx + dy * dy <= radiusSquared) {
        const float distance = sqrtf(dx * dx + dy * dy);
        const float normalized = radius > 0.0f ? distance / radius : 0.0f;
        const CRGB designed =
            (id_ == OverlayEventPatternId::CenterOutFlood ||
             id_ == OverlayEventPatternId::SpotlightSweep)
                ? diskColor(normalized)
                : color;
        claim(panel, bar, row, designed);
      }
    }
  }
}

CRGB OverlayEventPattern::inversionColor(const LedPanel& panel, uint8_t bar,
                                         uint16_t row) const {
  const CRGB base = panel.barPixel(bar, row);
  const uint16_t luminance =
      static_cast<uint16_t>((77U * base.r + 150U * base.g + 29U * base.b) >> 8);
  return luminance < 128U ? solidColor() : black;
}

CRGB OverlayEventPattern::snapshotColor(uint16_t index) const {
  const uint8_t value = snapshot_[index];
  if (value < 32U) return black;
  if (colorMode_ == colorModeClassic) {
    if (value < 96U) return CRGB(80, 80, 80);
    if (value < 160U) return CRGB(170, 170, 170);
    return highlightColor();
  }
  if (value < 96U) return scaleColor(colorA_, 80);
  if (value < 160U) return scaleColor(colorA_, 170);
  return colorA_;
}

void OverlayEventPattern::renderCurtain(LedPanel& panel, uint32_t elapsedMs) {
  const int16_t lead = static_cast<int16_t>((89UL * elapsedMs) / durationMs_);
  const int16_t first = lead - 29;
  const int16_t last = lead;
  const int16_t width = last - first + 1;
  for (int16_t row = first; row <= last; ++row) {
    CRGB color = solidColor();
    if (colorMode_ == colorModeCoreEdge || colorMode_ == colorModePearlescent) {
      const int16_t local = row - first;
      const int16_t edge = max<int16_t>(1, width / 5);
      if (local < edge || local >= width - edge) {
        color = colorMode_ == colorModePearlescent && local >= width - edge
                    ? colorB_ : colorA_;
      } else {
        color = highlightColor();
      }
    } else if (colorMode_ == colorModeGradient) {
      const uint8_t amount = static_cast<uint8_t>(
          clampUnit(static_cast<float>(row - first) /
                    max<int16_t>(1, width - 1)) * 255.0f + 0.5f);
      color = blendColor(colorA_, highlightColor(), amount);
    }
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      claim(panel, bar, row, color);
    }
  }
}

void OverlayEventPattern::renderBlackout(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 200U) {
    claimAll(panel, black);
    return;
  }
  if (elapsedMs < 400U) {
    const float phase = static_cast<float>(elapsedMs - 200U) / 200.0f;
    const float triangle = phase < 0.5f ? phase * 2.0f : (1.0f - phase) * 2.0f;
    const uint8_t value = static_cast<uint8_t>(triangle * 255.0f + 0.5f);
    claimAll(panel, scaleColor(solidColor(), value));
    return;
  }
  if (elapsedMs < 500U) {
    claimAll(panel, black);
    return;
  }
  const uint16_t released = min<uint16_t>(60U,
      static_cast<uint16_t>(((elapsedMs - 500U) / 80U) * 12U));
  claimRows(panel, released, 59, black);
}

void OverlayEventPattern::renderTakeover(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 240U) {
    const int16_t last = static_cast<int16_t>((59UL * elapsedMs) / 240UL);
    claimRows(panel, 0, last, solidColor());
  } else if (elapsedMs < 850U) {
    claimAll(panel, solidColor());
  } else {
    const uint16_t released = static_cast<uint16_t>(
        (60UL * (elapsedMs - 850U)) / 500UL);
    claimRows(panel, released, 59, solidColor());
  }
}

void OverlayEventPattern::renderShutter(LedPanel& panel, uint32_t elapsedMs) {
  const bool symmetric = colorMode_ == colorModeSymmetric;
  if (elapsedMs < 450U) {
    const int16_t n = static_cast<int16_t>(1U + (29UL * elapsedMs) / 450UL);
    claimShutterRows(panel, 0, n - 1, true);
    claimShutterRows(panel, 60 - n, 59, false);
  } else if (elapsedMs < 650U) {
    if (symmetric) {
      for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
        for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
          claim(panel, bar, row, lockdownColor(bar));
        }
      }
    } else {
      claimAll(panel, solidColor());
    }
  } else {
    const int16_t n = static_cast<int16_t>(30U -
        (30UL * (elapsedMs - 650U)) / 550UL);
    claimShutterRows(panel, 0, n - 1, true);
    claimShutterRows(panel, 60 - n, 59, false);
  }
}

void OverlayEventPattern::renderInversion(LedPanel& panel, uint32_t elapsedMs) {
  int16_t first = 0;
  int16_t last = 59;
  if (elapsedMs < 150U) {
    last = static_cast<int16_t>((59UL * elapsedMs) / 150UL);
  } else if (elapsedMs >= 650U) {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 650U)) / 300UL);
    last = static_cast<int16_t>(remaining) - 1;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (int16_t row = first; row <= last; ++row) {
      claim(panel, bar, row, inversionColor(panel, bar, row));
    }
  }
}

void OverlayEventPattern::renderScanBeam(LedPanel& panel, uint32_t elapsedMs) {
  const int16_t lead = static_cast<int16_t>((73UL * elapsedMs) / durationMs_);
  claimRows(panel, lead - 13, lead - 13, scanTrailColor(lead, lead - 13));
  if (colorMode_ == colorModeGradient) {
    for (int16_t row = lead - 12; row <= lead - 8; ++row) {
      claimRows(panel, row, row, scanTrailColor(lead, row));
    }
    claimRows(panel, lead - 7, lead, highlightColor());
  } else {
    claimRows(panel, lead - 7, lead,
              colorMode_ == colorModeCoreEdge ? highlightColor() : solidColor());
  }
}

void OverlayEventPattern::renderFlood(LedPanel& panel, uint32_t elapsedMs) {
  constexpr float centerX = panelWidthIn * 0.5f;
  constexpr float centerY = panelHeightIn * 0.5f - ledPitchIn * 0.5f;
  constexpr float maximumRadius = 21.0f;
  float radius = 0.0f;
  if (elapsedMs < 550U) {
    radius = 1.0f + 20.0f * elapsedMs / 550.0f;
  } else if (elapsedMs < 750U) {
    radius = maximumRadius;
  } else {
    radius = maximumRadius * (1.0f -
        static_cast<float>(elapsedMs - 750U) / 650.0f);
  }
  claimDisk(panel, centerX, centerY, radius, highlightColor());
}

void OverlayEventPattern::renderColorSlam(LedPanel& panel, uint32_t elapsedMs) {
  const CRGB target = solidColor();
  if (elapsedMs < 150U) {
    claimRows(panel, 0, static_cast<int16_t>((59UL * elapsedMs) / 150UL),
              highlightColor());
  } else if (elapsedMs < 500U) {
    claimAll(panel, highlightColor());
  } else if (elapsedMs < 700U) {
    const float t = static_cast<float>(elapsedMs - 500U) / 200.0f;
    const CRGB highlight = highlightColor();
    claimAll(panel, CRGB(lerpByte(highlight.r, target.r, t),
                         lerpByte(highlight.g, target.g, t),
                         lerpByte(highlight.b, target.b, t)));
  } else if (elapsedMs < 1050U) {
    claimAll(panel, target);
  } else {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 1050U)) / 400UL);
    claimRows(panel, 0, static_cast<int16_t>(remaining) - 1, target);
  }
}

void OverlayEventPattern::renderLockdown(LedPanel& panel, uint32_t elapsedMs) {
  auto claimLockdownBars = [this, &panel](uint8_t firstBar, uint8_t lastBar) {
    for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
      for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
        claim(panel, bar, row, lockdownColor(bar));
      }
    }
  };
  if (elapsedMs < 200U) {
    claimLockdownBars(2, 2);
  } else if (elapsedMs < 400U) {
    claimLockdownBars(1, 3);
  } else if (elapsedMs < 750U) {
    claimAll(panel, solidColor());
  } else if (elapsedMs < 1000U) {
    claimLockdownBars(1, 3);
  } else if (elapsedMs < 1250U) {
    claimLockdownBars(2, 2);
  } else {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 1250U)) / 200UL);
    for (int16_t row = 0; row < static_cast<int16_t>(remaining); ++row) {
      claim(panel, 2, row, lockdownColor(2));
    }
  }
}

void OverlayEventPattern::renderFreeze(LedPanel& panel, uint32_t elapsedMs) {
  int16_t last = 59;
  if (elapsedMs < 200U) {
    last = static_cast<int16_t>((59UL * elapsedMs) / 200UL);
  } else if (elapsedMs >= 1350U) {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 1350U)) / 550UL);
    last = static_cast<int16_t>(remaining) - 1;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (int16_t row = 0; row <= last; ++row) {
      const uint16_t index = physicalIndex(bar, static_cast<uint16_t>(row));
      claim(panel, bar, row, snapshotColor(index));
    }
  }
}

void OverlayEventPattern::renderImpactCross(LedPanel& panel,
                                            uint32_t elapsedMs) {
  int16_t halfLength = 3;
  uint8_t reachedBars = 1;
  if (elapsedMs < 200U) {
    halfLength = static_cast<int16_t>(3U + (21UL * elapsedMs) / 200UL);
    reachedBars = elapsedMs >= 140U ? 5 : elapsedMs >= 70U ? 3 : 1;
  } else if (elapsedMs < 550U) {
    halfLength = 24;
    reachedBars = 5;
  } else {
    const uint32_t releaseElapsed = elapsedMs - 550U;
    halfLength = static_cast<int16_t>(24U - (21UL * releaseElapsed) / 450UL);
    reachedBars = releaseElapsed < 150U ? 5 : releaseElapsed < 300U ? 3 : 1;
  }
  const CRGB vertical =
      colorMode_ == colorModeCoreEdge ? highlightColor() : solidColor();
  const CRGB horizontal =
      colorMode_ == colorModeCoreEdge ? colorA_ : solidColor();
  for (int16_t row = 30 - halfLength; row <= 30 + halfLength; ++row) {
    claim(panel, 2, row, vertical);
  }
  const uint8_t firstBar = reachedBars >= 5 ? 0 : reachedBars >= 3 ? 1 : 2;
  const uint8_t lastBar = reachedBars >= 5 ? 4 : reachedBars >= 3 ? 3 : 2;
  for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
    for (int16_t row = 26; row <= 33; ++row) {
      claim(panel, bar, row, horizontal);
    }
  }
  if (colorMode_ == colorModeCoreEdge) {
    for (int16_t row = 26; row <= 33; ++row) {
      claim(panel, 2, row, highlightColor());
    }
  }
}

void OverlayEventPattern::renderSpotlight(LedPanel& panel, uint32_t elapsedMs) {
  const float t = static_cast<float>(elapsedMs) / durationMs_;
  const float centerX = -8.5f + 34.0f * clampUnit(t);
  const float centerY = 10.0f + 18.0f * clampUnit(t);
  claimDisk(panel, centerX, centerY, 6.5f, solidColor());
}

void OverlayEventPattern::renderGuillotine(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 700U) {
    const float front = -13.0f + 86.0f * elapsedMs / 700.0f;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const int16_t x = static_cast<int16_t>(bar) - 2;
      for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
        const float q = static_cast<float>(row) - 4.0f * x;
        if (q < front - 5.0f) claim(panel, bar, row, black);
        else if (q <= front + 5.0f) {
          const float distance = fabsf(q - front);
          const CRGB blade = colorMode_ == colorModeCoreEdge
                                 ? (distance <= 3.0f ? highlightColor() : colorA_)
                                 : solidColor();
          claim(panel, bar, row, blade);
        }
      }
    }
  } else if (elapsedMs < 800U) {
    claimAll(panel, black);
  } else {
    const uint16_t released = static_cast<uint16_t>(
        (60UL * (elapsedMs - 800U)) / 350UL);
    claimRows(panel, released, 59, black);
  }
}

void OverlayEventPattern::renderEnergyClamp(LedPanel& panel,
                                            uint32_t elapsedMs) {
  if (elapsedMs < 800U) {
    const int16_t lower = static_cast<int16_t>(
        5U + (24UL * elapsedMs + 400U) / 800U);
    const int16_t upper = static_cast<int16_t>(
        54U - (24UL * elapsedMs + 400U) / 800U);
    claimRows(panel, lower + 1, upper - 1, black);
    for (int16_t row = lower - 5; row <= lower; ++row) {
      const CRGB color = colorMode_ == colorModeCoreEdge && row >= lower - 1
                             ? highlightColor() : solidColor();
      claimRows(panel, row, row, color);
    }
    for (int16_t row = upper; row <= upper + 5; ++row) {
      const CRGB color = colorMode_ == colorModeCoreEdge && row <= upper + 1
                             ? highlightColor() : solidColor();
      claimRows(panel, row, row, color);
    }
  } else if (elapsedMs < 1000U) {
    claimRows(panel, 22, 37, solidColor());
  } else {
    const int16_t half = static_cast<int16_t>(
        7U - (7UL * (elapsedMs - 1000U)) / 500UL);
    claimRows(panel, 30 - half, 29 + half, solidColor());
  }
}

void OverlayEventPattern::renderPowerSurge(LedPanel& panel,
                                           uint32_t elapsedMs) {
  auto claimPacket = [this, &panel](uint8_t firstBar, uint8_t lastBar,
                                    int16_t head, int16_t minimumRow) {
    for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
      for (int16_t row = max<int16_t>(minimumRow, head - 17);
           row <= head - 6; ++row) {
        claim(panel, bar, row, powerTrailColor(bar, head, row));
      }
      for (int16_t row = max<int16_t>(minimumRow, head - 5);
           row <= head; ++row) {
        claim(panel, bar, row, powerHeadColor());
      }
    }
  };

  if (elapsedMs >= 250U && elapsedMs < 470U) {
    for (uint8_t bar = 1; bar <= 3; ++bar) {
      for (uint16_t row = 16; row <= 20; ++row) {
        claim(panel, bar, row, colorA_);
      }
    }
  } else if (elapsedMs >= 470U && elapsedMs < 520U) {
    claimRows(panel, 16, 20, colorA_);
  }

  const int16_t centerHead = static_cast<int16_t>((77UL * elapsedMs) / 1050UL);
  if (elapsedMs < 1050U) claimPacket(2, 2, centerHead, 0);

  if (elapsedMs >= 300U && elapsedMs < 1250U) {
    const int16_t head = static_cast<int16_t>(18U +
        (59UL * (elapsedMs - 300U)) / 950UL);
    claimPacket(1, 3, head, 18);
  }
  if (elapsedMs >= 470U && elapsedMs < 1400U) {
    const int16_t head = static_cast<int16_t>(18U +
        (59UL * (elapsedMs - 470U)) / 930UL);
    claimPacket(0, 0, head, 18);
    claimPacket(4, 4, head, 18);
  }
}

float OverlayEventPattern::clamp01(float value) { return clampUnit(value); }

uint8_t OverlayEventPattern::lerpByte(uint8_t first, uint8_t second,
                                      float amount) {
  amount = clampUnit(amount);
  return static_cast<uint8_t>(first + (second - first) * amount + 0.5f);
}

uint16_t OverlayEventPattern::interpolateRow(uint16_t first, uint16_t second,
                                             uint32_t elapsed,
                                             uint32_t duration) {
  return static_cast<uint16_t>(first +
      ((static_cast<uint32_t>(second - first) * elapsed) / duration));
}

void OverlayEventPatternSelector::reset() {
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) weights_[i] = 1;
  for (uint8_t i = 0; i < recentHistoryCount; ++i) {
    recent_[i] = OverlayEventPatternId::Count;
  }
  previous_ = OverlayEventPatternId::Count;
}

OverlayEventPatternId OverlayEventPatternSelector::chooseNext() {
  uint16_t total = 0;
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    bool recent = false;
    for (uint8_t history = 0; history < recentHistoryCount; ++history) {
      if (recent_[history] == static_cast<OverlayEventPatternId>(i)) {
        recent = true;
        break;
      }
    }
    if (!recent) total += weights_[i];
  }
  // There are 15 effects and only four cooldown slots, so this is defensive
  // rather than expected. If the catalogue changes later, fall back to the
  // least-recently-used history slot instead of returning a stale effect.
  if (total == 0) {
    const OverlayEventPatternId selected = recent_[recentHistoryCount - 1];
    for (uint8_t history = recentHistoryCount - 1; history > 0; --history) {
      recent_[history] = recent_[history - 1];
    }
    recent_[0] = selected;
    previous_ = selected;
    return selected;
  }

  uint16_t roll = static_cast<uint16_t>(random(total));
  uint8_t selected = 0;
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    bool recent = false;
    for (uint8_t history = 0; history < recentHistoryCount; ++history) {
      if (recent_[history] == static_cast<OverlayEventPatternId>(i)) {
        recent = true;
        break;
      }
    }
    if (recent) continue;
    if (roll < weights_[i]) {
      selected = i;
      break;
    }
    roll -= weights_[i];
  }
  for (uint8_t history = recentHistoryCount - 1; history > 0; --history) {
    recent_[history] = recent_[history - 1];
  }
  recent_[0] = static_cast<OverlayEventPatternId>(selected);
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    if (i == selected) weights_[i] = 1;
    else if (weights_[i] < maximumWeight) ++weights_[i];
  }
  previous_ = static_cast<OverlayEventPatternId>(selected);
  return previous_;
}
