#include "patterns/triggered_pulse_pattern.h"

TriggeredPulsePattern::TriggeredPulsePattern(uint32_t travelTimeMs,
                                             uint8_t trailLength,
                                             uint8_t maximumBrightness,
                                             bool reverse)
    : travelTimeMs_(travelTimeMs),
      trailLength_(trailLength),
      maximumBrightness_(maximumBrightness),
      reverse_(reverse) {}

void TriggeredPulsePattern::begin(LedPanel& panel, const VisualContext&) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
      pulses_[bar][slot].active = false;
    }
  }
  panel.clear();
}

bool TriggeredPulsePattern::trigger(uint8_t bar, const CRGB& color,
                                    uint32_t nowMs) {
  if (bar >= LedConfig::barCount) return false;
  for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
    Pulse& pulse = pulses_[bar][slot];
    if (pulse.active) continue;
    pulse.spawnedAt = nowMs;
    pulse.color = color;
    pulse.active = true;
    return true;
  }
  return false;
}

bool TriggeredPulsePattern::update(LedPanel& panel,
                                   const VisualContext& context) {
  const uint32_t tailTimeMs = travelTimeMs_ == 0
      ? 0
      : (travelTimeMs_ * trailLength_) / LedConfig::ledsPerBar;

  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    panel.fillBar(bar, CRGB::Black);
    for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
      Pulse& pulse = pulses_[bar][slot];
      if (!pulse.active) continue;

      const uint32_t age = context.nowMs - pulse.spawnedAt;
      if (travelTimeMs_ == 0 || age > travelTimeMs_ + tailTimeMs) {
        pulse.active = false;
        continue;
      }

      int16_t head = static_cast<int16_t>(
          (static_cast<uint32_t>(LedConfig::ledsPerBar - 1) *
           min(age, travelTimeMs_)) /
          travelTimeMs_);
      if (reverse_) head = LedConfig::ledsPerBar - 1 - head;
      for (uint8_t tail = 0; tail <= trailLength_; ++tail) {
        const int16_t position = reverse_ ? head + tail : head - tail;
        if (position < 0 ||
            position >= static_cast<int16_t>(LedConfig::ledsPerBar)) {
          continue;
        }
        const uint8_t brightness = trailLength_ == 0
            ? maximumBrightness_
            : static_cast<uint8_t>(
                  (static_cast<uint16_t>(maximumBrightness_) *
                   (trailLength_ + 1 - tail)) /
                  (trailLength_ + 1));
        CRGB color = pulse.color;
        color.nscale8_video(brightness);
        panel.blendBarPixelByMaximum(bar, position, color);
      }
    }
  }
  return false;
}
