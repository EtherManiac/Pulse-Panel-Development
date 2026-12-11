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

const char* const names[overlayEventPatternCount] = {
    "01 White Curtain Wipe", "02 Blackout Shock",   "03 Color Takeover",
    "04 Closing Shutter",    "05 Contrast Inversion", "06 White Scan Beam",
    "07 Center-Out Flood",   "08 Color Slam",       "09 Bar Lockdown",
    "10 Monochrome Freeze",  "11 Impact Cross",     "12 Spotlight Sweep",
    "13 Guillotine",          "14 Energy Clamp",     "15 Power Surge",
};

constexpr CRGB white = CRGB(255, 255, 255);
constexpr CRGB black = CRGB(0, 0, 0);
constexpr CRGB electricBlue = CRGB(32, 92, 255);
constexpr CRGB warmWhite = CRGB(255, 229, 176);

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

float clampUnit(float value) {
  return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}
}  // namespace

const char* overlayEventPatternName(OverlayEventPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  return index < overlayEventPatternCount ? names[index] : "Unknown overlay";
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
      if (dx * dx + dy * dy <= radiusSquared) claim(panel, bar, row, color);
    }
  }
}

CRGB OverlayEventPattern::inversionColor(const LedPanel& panel, uint8_t bar,
                                         uint16_t row) const {
  const CRGB base = panel.barPixel(bar, row);
  const uint16_t luminance =
      static_cast<uint16_t>((77U * base.r + 150U * base.g + 29U * base.b) >> 8);
  return luminance < 128U ? white : black;
}

CRGB OverlayEventPattern::snapshotColor(uint16_t index) const {
  const uint8_t value = snapshot_[index];
  if (value < 32U) return black;
  if (value < 96U) return CRGB(80, 80, 80);
  if (value < 160U) return CRGB(170, 170, 170);
  return white;
}

void OverlayEventPattern::renderCurtain(LedPanel& panel, uint32_t elapsedMs) {
  const int16_t lead = static_cast<int16_t>((89UL * elapsedMs) / durationMs_);
  claimRows(panel, lead - 29, lead, white);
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
    claimAll(panel, CRGB(value, value, value));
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
    claimRows(panel, 0, last, electricBlue);
  } else if (elapsedMs < 850U) {
    claimAll(panel, electricBlue);
  } else {
    const uint16_t released = static_cast<uint16_t>(
        (60UL * (elapsedMs - 850U)) / 500UL);
    claimRows(panel, released, 59, electricBlue);
  }
}

void OverlayEventPattern::renderShutter(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 450U) {
    const int16_t n = static_cast<int16_t>(1U + (29UL * elapsedMs) / 450UL);
    claimRows(panel, 0, n - 1, white);
    claimRows(panel, 60 - n, 59, white);
  } else if (elapsedMs < 650U) {
    claimAll(panel, white);
  } else {
    const int16_t n = static_cast<int16_t>(30U -
        (30UL * (elapsedMs - 650U)) / 550UL);
    claimRows(panel, 0, n - 1, white);
    claimRows(panel, 60 - n, 59, white);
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
  claimRows(panel, lead - 13, lead - 8, electricBlue);
  claimRows(panel, lead - 7, lead, white);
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
  claimDisk(panel, centerX, centerY, radius, white);
}

void OverlayEventPattern::renderColorSlam(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 150U) {
    claimRows(panel, 0, static_cast<int16_t>((59UL * elapsedMs) / 150UL), white);
  } else if (elapsedMs < 500U) {
    claimAll(panel, white);
  } else if (elapsedMs < 700U) {
    const float t = static_cast<float>(elapsedMs - 500U) / 200.0f;
    claimAll(panel, CRGB(lerpByte(255, 32, t), lerpByte(255, 92, t),
                         lerpByte(255, 255, t)));
  } else if (elapsedMs < 1050U) {
    claimAll(panel, electricBlue);
  } else {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 1050U)) / 400UL);
    claimRows(panel, 0, static_cast<int16_t>(remaining) - 1, electricBlue);
  }
}

void OverlayEventPattern::renderLockdown(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 200U) {
    claimBars(panel, 2, 2, white);
  } else if (elapsedMs < 400U) {
    claimBars(panel, 1, 3, white);
  } else if (elapsedMs < 750U) {
    claimAll(panel, white);
  } else if (elapsedMs < 1000U) {
    claimBars(panel, 1, 3, white);
  } else if (elapsedMs < 1250U) {
    claimBars(panel, 2, 2, white);
  } else {
    const uint16_t remaining = static_cast<uint16_t>(
        60U - (60UL * (elapsedMs - 1250U)) / 200UL);
    for (int16_t row = 0; row < static_cast<int16_t>(remaining); ++row) {
      claim(panel, 2, row, white);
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
  for (int16_t row = 30 - halfLength; row <= 30 + halfLength; ++row) {
    claim(panel, 2, row, white);
  }
  const uint8_t firstBar = reachedBars >= 5 ? 0 : reachedBars >= 3 ? 1 : 2;
  const uint8_t lastBar = reachedBars >= 5 ? 4 : reachedBars >= 3 ? 3 : 2;
  for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
    for (int16_t row = 26; row <= 33; ++row) claim(panel, bar, row, white);
  }
}

void OverlayEventPattern::renderSpotlight(LedPanel& panel, uint32_t elapsedMs) {
  const float t = static_cast<float>(elapsedMs) / durationMs_;
  const float centerX = -8.5f + 34.0f * clampUnit(t);
  const float centerY = 10.0f + 18.0f * clampUnit(t);
  claimDisk(panel, centerX, centerY, 6.5f, warmWhite);
}

void OverlayEventPattern::renderGuillotine(LedPanel& panel, uint32_t elapsedMs) {
  if (elapsedMs < 700U) {
    const float front = -13.0f + 86.0f * elapsedMs / 700.0f;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const int16_t x = static_cast<int16_t>(bar) - 2;
      for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
        const float q = static_cast<float>(row) - 4.0f * x;
        if (q < front - 5.0f) claim(panel, bar, row, black);
        else if (q <= front + 5.0f) claim(panel, bar, row, white);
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
    claimRows(panel, lower - 5, lower, white);
    claimRows(panel, upper, upper + 5, white);
  } else if (elapsedMs < 1000U) {
    claimRows(panel, 22, 37, white);
  } else {
    const int16_t half = static_cast<int16_t>(
        7U - (7UL * (elapsedMs - 1000U)) / 500UL);
    claimRows(panel, 30 - half, 29 + half, white);
  }
}

void OverlayEventPattern::renderPowerSurge(LedPanel& panel,
                                           uint32_t elapsedMs) {
  auto claimPacket = [this, &panel](uint8_t firstBar, uint8_t lastBar,
                                    int16_t head, int16_t minimumRow) {
    for (uint8_t bar = firstBar; bar <= lastBar; ++bar) {
      for (int16_t row = max<int16_t>(minimumRow, head - 17);
           row <= head - 6; ++row) claim(panel, bar, row, electricBlue);
      for (int16_t row = max<int16_t>(minimumRow, head - 5);
           row <= head; ++row) claim(panel, bar, row, white);
    }
  };

  if (elapsedMs >= 250U && elapsedMs < 470U) {
    for (uint8_t bar = 1; bar <= 3; ++bar) {
      for (uint16_t row = 16; row <= 20; ++row) claim(panel, bar, row, electricBlue);
    }
  } else if (elapsedMs >= 470U && elapsedMs < 520U) {
    claimRows(panel, 16, 20, electricBlue);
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
