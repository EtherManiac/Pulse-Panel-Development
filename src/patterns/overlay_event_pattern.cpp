#include "patterns/overlay_event_pattern.h"

#include <math.h>

#include "config/led_config.h"

namespace {
constexpr float panelWidthIn = 26.4f;
constexpr float panelHeightIn = 38.0f;
constexpr float barPitchIn = 6.6f;
constexpr float ledPitchIn = 38.0f / 59.0f;
constexpr float pi = 3.14159265f;

const char* const names[overlayEventPatternCount] = {
    "01 White Curtain Wipe", "02 Blackout Shock",   "03 Color Takeover",
    "04 Closing Shutter",    "05 Contrast Inversion", "06 White Scan Beam",
    "07 Center-Out Flood",   "08 Color Slam",       "09 Bar Lockdown",
    "10 Monochrome Freeze",  "11 Impact Cross",     "12 Spotlight Sweep",
    "13 Guillotine",          "14 Energy Clamp",     "15 Power Surge",
};

const CRGB palette[] = {
    CRGB::White, CRGB(0xDD, 0xEE, 0xFF), CRGB(0xFF, 0xE5, 0xB0),
    CRGB(0x20, 0x5C, 0xFF), CRGB(0x00, 0xDF, 0xFF), CRGB(0xFF, 0xAA, 0x20),
    CRGB(0xFF, 0x20, 0x38), CRGB(0xA0, 0x40, 0xFF),
};

float smoothstep(float value) {
  value = value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
  return value * value * (3.0f - 2.0f * value);
}

float envelope(float progress, float attack, float release) {
  if (progress < attack) return smoothstep(progress / attack);
  if (progress > 1.0f - release) {
    return smoothstep((1.0f - progress) / release);
  }
  return 1.0f;
}
}  // namespace

const char* overlayEventPatternName(OverlayEventPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  return index < overlayEventPatternCount ? names[index] : "Unknown overlay";
}

void OverlayEventPattern::begin(LedPanel&, const VisualContext&) {
  active_ = false;
}

bool OverlayEventPattern::update(LedPanel& panel, const VisualContext& context) {
  if (!active_) return false;
  const uint32_t elapsed = context.nowMs - startedMs_;
  if (elapsed >= durationMs_) {
    active_ = false;
    return true;
  }
  render(panel, static_cast<float>(elapsed) / durationMs_);
  return false;
}

void OverlayEventPattern::trigger(LedPanel& panel, const VisualContext& context,
                                  OverlayEventPatternId id) {
  id_ = id;
  startedMs_ = context.nowMs;
  active_ = true;
  randomState_ = (0x71E5C0DEUL + static_cast<uint8_t>(id_) * 7919UL) ^
                 (context.nowMs * 2654435761UL);
  primaryColor_ = randomByte(6);
  secondaryColor_ = static_cast<uint8_t>(6U + randomByte(2));
  direction_ = randomByte(4);
  originX_ = randomFloat(9.0f, 17.4f);
  originY_ = randomFloat(15.0f, 23.0f);
  parameterA_ = randomFloat(0.0f, 1.0f);
  parameterB_ = randomFloat(0.0f, 1.0f);
  durationMs_ = 1000;

  switch (id_) {
    case OverlayEventPatternId::WhiteCurtainWipe: durationMs_ = 600 + randomRange(601); break;
    case OverlayEventPatternId::BlackoutShock: durationMs_ = 500 + randomRange(401); break;
    case OverlayEventPatternId::ColorTakeover: durationMs_ = 800 + randomRange(1201); break;
    case OverlayEventPatternId::ClosingShutter: durationMs_ = 800 + randomRange(701); break;
    case OverlayEventPatternId::ContrastInversion: durationMs_ = 500 + randomRange(701); break;
    case OverlayEventPatternId::WhiteScanBeam: durationMs_ = 500 + randomRange(701); break;
    case OverlayEventPatternId::CenterOutFlood: durationMs_ = 800 + randomRange(801); break;
    case OverlayEventPatternId::ColorSlam: durationMs_ = 600 + randomRange(901); break;
    case OverlayEventPatternId::BarLockdown: durationMs_ = 1000 + randomRange(1001); break;
    case OverlayEventPatternId::MonochromeFreeze:
      durationMs_ = 1200 + randomRange(1301);
      for (uint16_t i = 0; i < LedConfig::ledCount; ++i) {
        const CRGB base = panel.physicalLed(i);
        snapshot_[i] = static_cast<uint8_t>((77U * base.r + 150U * base.g +
                                             29U * base.b) >> 8);
      }
      break;
    case OverlayEventPatternId::ImpactCross: durationMs_ = 600 + randomRange(601); break;
    case OverlayEventPatternId::SpotlightSweep: durationMs_ = 800 + randomRange(1001); break;
    case OverlayEventPatternId::Guillotine: durationMs_ = 500 + randomRange(701); break;
    case OverlayEventPatternId::EnergyClamp: durationMs_ = 1000 + randomRange(1001); break;
    case OverlayEventPatternId::PowerSurge: durationMs_ = 700 + randomRange(801); break;
    case OverlayEventPatternId::Count: active_ = false; break;
  }
  for (uint8_t i = 0; i < LedConfig::barCount; ++i) order_[i] = i;
  for (uint8_t i = 0; i < LedConfig::barCount; ++i) {
    const uint8_t swap = static_cast<uint8_t>(i + randomByte(LedConfig::barCount - i));
    const uint8_t temp = order_[i]; order_[i] = order_[swap]; order_[swap] = temp;
  }
}

void OverlayEventPattern::cancel() { active_ = false; }
bool OverlayEventPattern::active() const { return active_; }
OverlayEventPatternId OverlayEventPattern::activeId() const { return id_; }

void OverlayEventPattern::render(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = clamp01(static_cast<float>(elapsedMs) / durationMs_);
  switch (id_) {
    case OverlayEventPatternId::WhiteCurtainWipe: renderCurtain(panel, progress); break;
    case OverlayEventPatternId::BlackoutShock: renderBlackout(panel, progress); break;
    case OverlayEventPatternId::ColorTakeover: renderTakeover(panel, progress); break;
    case OverlayEventPatternId::ClosingShutter: renderShutter(panel, progress); break;
    case OverlayEventPatternId::ContrastInversion: renderInversion(panel, progress); break;
    case OverlayEventPatternId::WhiteScanBeam: renderScanBeam(panel, progress); break;
    case OverlayEventPatternId::CenterOutFlood: renderFlood(panel, progress); break;
    case OverlayEventPatternId::ColorSlam: renderColorSlam(panel, progress); break;
    case OverlayEventPatternId::BarLockdown: renderLockdown(panel, progress); break;
    case OverlayEventPatternId::MonochromeFreeze: renderFreeze(panel, progress); break;
    case OverlayEventPatternId::ImpactCross: renderImpactCross(panel, progress); break;
    case OverlayEventPatternId::SpotlightSweep: renderSpotlight(panel, progress); break;
    case OverlayEventPatternId::Guillotine: renderGuillotine(panel, progress); break;
    case OverlayEventPatternId::EnergyClamp: renderEnergyClamp(panel, progress); break;
    case OverlayEventPatternId::PowerSurge: renderPowerSurge(panel, progress); break;
    case OverlayEventPatternId::Count: break;
  }
}

void OverlayEventPattern::paint(LedPanel& panel, uint8_t bar, uint16_t position,
                                const CRGB& color, uint8_t opacity) {
  if (opacity == 0) return;
  const CRGB base = panel.barPixel(bar, position);
  panel.setBarPixel(bar, position, CRGB::blend(base, color, opacity));
}

void OverlayEventPattern::paintBaseGain(LedPanel& panel, uint8_t bar,
                                         uint16_t position, uint8_t gain) {
  CRGB base = panel.barPixel(bar, position);
  base.nscale8_video(gain);
  panel.setBarPixel(bar, position, base);
}

float OverlayEventPattern::axis(uint8_t bar, uint16_t position) const {
  const float x = static_cast<float>(bar) / (LedConfig::barCount - 1U);
  const float y = static_cast<float>(position) / (LedConfig::ledsPerBar - 1U);
  return direction_ == 0 ? y : direction_ == 1 ? 1.0f - y : direction_ == 2 ? x : 1.0f - x;
}
float OverlayEventPattern::xInches(uint8_t bar) const { return bar * barPitchIn; }
float OverlayEventPattern::yInches(uint16_t position) const { return position * ledPitchIn; }

CRGB OverlayEventPattern::eventColor(uint8_t index) const {
  CRGB color = palette[index % (sizeof(palette) / sizeof(palette[0]))];
  color.nscale8_video(185);
  return color;
}

CRGB OverlayEventPattern::snapshotColor(uint16_t index) const {
  const uint8_t value = snapshot_[index];
  const uint8_t contrasted = value < 32 ? 0 : static_cast<uint8_t>(
      min<uint16_t>(255, 128U + static_cast<uint16_t>(value) * 2U));
  CRGB color(contrasted, contrasted, contrasted);
  color.nscale8_video(190);
  return color;
}

void OverlayEventPattern::renderCurtain(LedPanel& panel, float progress) {
  const float travel = progress * 1.55f - 0.275f;
  const float width = 0.42f + parameterA_ * 0.28f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float d = fabsf(axis(bar, p) - travel);
    if (d < width) paint(panel, bar, p, eventColor(primaryColor_ < 3 ? primaryColor_ : 0), toByte(1.0f - clamp01(d / width)));
  }
}

void OverlayEventPattern::renderBlackout(LedPanel& panel, float progress) {
  const float attack = smoothstep(min(1.0f, progress * 4.0f));
  float gain = 1.0f - attack * 0.98f;
  if (progress > 0.32f && progress < 0.62f) {
    const float t = (progress - 0.32f) / 0.30f;
    gain = 1.0f - smoothstep(t) * 0.98f;
    if (t > 0.55f) paintBaseGain(panel, 0, 0, 0);
  }
  if (progress > 0.62f) gain = smoothstep((progress - 0.62f) / 0.38f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    if (progress > 0.42f && progress < 0.58f) paint(panel, bar, p, eventColor(0), 220);
    else paintBaseGain(panel, bar, p, toByte(gain));
  }
}

void OverlayEventPattern::renderTakeover(LedPanel& panel, float progress) {
  const float amount = envelope(progress, 0.15f, 0.25f);
  const CRGB color = eventColor(primaryColor_);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) paint(panel, bar, p, color, toByte(amount * 230.0f));
}

void OverlayEventPattern::renderShutter(LedPanel& panel, float progress) {
  const float close = progress < 0.48f ? smoothstep(progress / 0.48f) : progress > 0.58f ? 1.0f - smoothstep((progress - 0.58f) / 0.42f) : 1.0f;
  const bool vertical = direction_ < 2;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float coordinate = vertical ? static_cast<float>(p) / 59.0f : static_cast<float>(bar) / 4.0f;
    const float distanceFromCenter = fabsf(coordinate - 0.5f);
    if (distanceFromCenter > 0.5f * (1.0f - close)) paint(panel, bar, p, eventColor(primaryColor_ < 3 ? primaryColor_ : 0), 240);
  }
}

void OverlayEventPattern::renderInversion(LedPanel& panel, float progress) {
  const float amount = envelope(progress, 0.18f, 0.25f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    CRGB base = panel.barPixel(bar, p);
    const CRGB inverse(255 - base.r, 255 - base.g, 255 - base.b);
    panel.setBarPixel(bar, p, CRGB::blend(base, inverse, toByte(amount * 205.0f)));
  }
}

void OverlayEventPattern::renderScanBeam(LedPanel& panel, float progress) {
  const float center = progress * 1.4f - 0.2f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float d = fabsf(axis(bar, p) - center);
    paintBaseGain(panel, bar, p, d < 0.18f ? 90 : 55);
    if (d < 0.13f) paint(panel, bar, p, eventColor(0), toByte(1.0f - d / 0.13f));
  }
}

void OverlayEventPattern::renderFlood(LedPanel& panel, float progress) {
  const float radius = progress < 0.55f ? progress / 0.55f * 1.2f : 1.2f;
  const float recovery = progress > 0.62f ? 1.0f - (progress - 0.62f) / 0.38f : 1.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float dx = xInches(bar) - originX_;
    const float dy = yInches(p) - originY_;
    const float distance = sqrtf(dx * dx + dy * dy) / 20.0f;
    if (distance < radius) paint(panel, bar, p, eventColor(primaryColor_), toByte(recovery * 235.0f));
  }
}

void OverlayEventPattern::renderColorSlam(LedPanel& panel, float progress) {
  const CRGB first = eventColor(primaryColor_);
  const CRGB second = eventColor(secondaryColor_);
  CRGB color = progress < 0.35f ? CRGB::blend(CRGB::Black, first, toByte(progress / 0.35f)) :
               progress < 0.65f ? CRGB::blend(first, second, toByte((progress - 0.35f) / 0.30f)) : second;
  const uint8_t opacity = progress > 0.65f ? toByte((1.0f - progress) / 0.35f * 220.0f) : 220;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) paint(panel, bar, p, color, opacity);
}

void OverlayEventPattern::renderLockdown(LedPanel& panel, float progress) {
  const float locked = progress < 0.62f ? progress / 0.62f * 5.0f : 5.0f;
  const float release = progress > 0.68f ? (progress - 0.68f) / 0.32f * 5.0f : 0.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t rank = order_[bar];
    const float amount = rank < locked ? (rank < release ? 0.0f : 1.0f) : 0.0f;
    for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) if (amount > 0) paint(panel, bar, p, eventColor(primaryColor_ < 3 ? primaryColor_ : 0), 235);
  }
}

void OverlayEventPattern::renderFreeze(LedPanel& panel, float progress) {
  const float amount = envelope(progress, 0.14f, 0.25f);
  const uint8_t opacity = toByte(amount * 220.0f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    panel.setBarPixel(bar, p, CRGB::blend(panel.barPixel(bar, p), snapshotColor(bar * 60 + p), opacity));
  }
}

void OverlayEventPattern::renderImpactCross(LedPanel& panel, float progress) {
  const float radius = progress < 0.55f ? progress / 0.55f : 1.0f - (progress - 0.55f) / 0.45f;
  const float reachX = radius * 13.2f;
  const float reachY = radius * 15.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    if (fabsf(xInches(bar) - originX_) < 3.0f || fabsf(yInches(p) - originY_) < 2.0f) {
      if (fabsf(xInches(bar) - originX_) <= reachX || fabsf(yInches(p) - originY_) <= reachY) paint(panel, bar, p, eventColor(0), 235);
    }
  }
}

void OverlayEventPattern::renderSpotlight(LedPanel& panel, float progress) {
  const float centerBar = -1.0f + progress * 6.0f;
  const float centerY = 8.0f + progress * 22.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float dx = (static_cast<float>(bar) - centerBar) * barPitchIn;
    const float dy = yInches(p) - centerY;
    const float distance = sqrtf(dx * dx + dy * dy);
    paintBaseGain(panel, bar, p, distance < 8.0f ? 160 : 55);
    if (distance < 6.5f) paint(panel, bar, p, eventColor(2), toByte((1.0f - distance / 6.5f) * 220.0f));
  }
}

void OverlayEventPattern::renderGuillotine(LedPanel& panel, float progress) {
  const float line = -0.25f + progress * 1.5f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float signedDistance = static_cast<float>(p) / 59.0f - (line + static_cast<float>(bar) * 0.10f);
    if (signedDistance < -0.08f) paint(panel, bar, p, CRGB::Black, 255);
    else if (fabsf(signedDistance) < 0.08f) paint(panel, bar, p, eventColor(0), 240);
  }
}

void OverlayEventPattern::renderEnergyClamp(LedPanel& panel, float progress) {
  const float top = progress < 0.65f ? progress / 0.65f * 0.5f : 0.5f;
  const float bottom = 1.0f - top;
  const float innerGain = progress > 0.65f ? 80.0f : 255.0f - progress / 0.65f * 175.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float y = static_cast<float>(p) / 59.0f;
    if (y > top && y < bottom) paintBaseGain(panel, bar, p, static_cast<uint8_t>(innerGain));
    if (fabsf(y - top) < 0.08f || fabsf(y - bottom) < 0.08f) paint(panel, bar, p, eventColor(primaryColor_ < 3 ? primaryColor_ : 0), 235);
  }
}

void OverlayEventPattern::renderPowerSurge(LedPanel& panel, float progress) {
  const float centerHead = progress * 1.25f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) for (uint16_t p = 0; p < LedConfig::ledsPerBar; ++p) {
    const float y = static_cast<float>(p) / 59.0f;
    const float packet = fabsf(y - (1.0f - centerHead));
    if (packet < 0.09f) paint(panel, bar, p, eventColor(0), 235);
    else if (packet < 0.25f) paint(panel, bar, p, eventColor(3), toByte((0.25f - packet) / 0.16f * 150.0f));
    if (progress > 0.42f && bar != 2) {
      const float branch = (progress - 0.42f) / 0.58f;
      const float target = 0.48f - fabsf(static_cast<float>(bar) - 2.0f) * 0.08f;
      if (fabsf(y - (target - branch * 0.3f)) < 0.07f) paint(panel, bar, p, eventColor(0), 235);
    }
  }
}

float OverlayEventPattern::clamp01(float value) {
  return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}
uint8_t OverlayEventPattern::toByte(float value) {
  return static_cast<uint8_t>(value <= 0.0f ? 0 : value >= 255.0f ? 255 : value);
}
uint32_t OverlayEventPattern::nextRandom() {
  randomState_ = randomState_ * 1664525UL + 1013904223UL;
  return randomState_;
}
uint8_t OverlayEventPattern::randomByte(uint8_t limit) {
  return limit == 0 ? 0 : static_cast<uint8_t>(nextRandom() % limit);
}
uint16_t OverlayEventPattern::randomRange(uint16_t limit) {
  return limit == 0 ? 0 : static_cast<uint16_t>(nextRandom() % limit);
}
float OverlayEventPattern::randomFloat(float minimum, float maximum) {
  return minimum + (static_cast<float>(nextRandom() & 0xFFFFU) / 65535.0f) * (maximum - minimum);
}

void OverlayEventPatternSelector::reset() {
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) weights_[i] = 1;
  previous_ = OverlayEventPatternId::Count;
}

OverlayEventPatternId OverlayEventPatternSelector::chooseNext() {
  uint16_t total = 0;
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    if (static_cast<OverlayEventPatternId>(i) != previous_) total += weights_[i];
  }
  if (total == 0) return OverlayEventPatternId::WhiteCurtainWipe;
  uint16_t roll = static_cast<uint16_t>(random(total));
  uint8_t selected = 0;
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    if (static_cast<OverlayEventPatternId>(i) == previous_) continue;
    if (roll < weights_[i]) { selected = i; break; }
    roll -= weights_[i];
  }
  for (uint8_t i = 0; i < overlayEventPatternCount; ++i) {
    if (i == selected) weights_[i] = 1;
    else if (weights_[i] < maximumWeight) ++weights_[i];
  }
  previous_ = static_cast<OverlayEventPatternId>(selected);
  return previous_;
}
