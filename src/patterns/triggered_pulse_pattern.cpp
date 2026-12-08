#include "patterns/triggered_pulse_pattern.h"

TriggeredPulsePattern::TriggeredPulsePattern(uint32_t travelTimeMs,
                                             uint8_t trailLength,
                                             uint8_t maximumBrightness,
                                             bool reverse,
                                             uint16_t growthTimeMsPerPixel,
                                             bool growWhileMoving)
    : travelTimeMs_(travelTimeMs),
      trailLength_(trailLength),
      maximumBrightness_(maximumBrightness),
      reverse_(reverse),
      growthTimeMsPerPixel_(max<uint16_t>(1, growthTimeMsPerPixel)),
      growWhileMoving_(growWhileMoving) {}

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
  if (!beginHold(bar, color, nowMs)) return false;
  endHold(bar, nowMs);
  return true;
}

bool TriggeredPulsePattern::beginHold(uint8_t bar, const CRGB& color,
                                      uint32_t nowMs) {
  if (bar >= LedConfig::barCount) return false;
  for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
    Pulse& pulse = pulses_[bar][slot];
    if (pulse.active) continue;
    pulse.spawnedAt = nowMs;
    pulse.releasedAt = nowMs;
    pulse.color = color;
    pulse.active = true;
    pulse.held = true;
    return true;
  }
  return false;
}

void TriggeredPulsePattern::endHold(uint8_t bar, uint32_t nowMs) {
  if (bar >= LedConfig::barCount) return;
  // Only one physical button feeds each bar, so the active held entity is the
  // one that belongs to this release edge.
  for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
    Pulse& pulse = pulses_[bar][slot];
    if (!pulse.active || !pulse.held) continue;
    pulse.releasedAt = nowMs;
    pulse.held = false;
    return;
  }
}

bool TriggeredPulsePattern::update(LedPanel& panel,
                                   const VisualContext& context) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    panel.fillBar(bar, CRGB::Black);
    for (uint8_t slot = 0; slot < maxPulsesPerBar; ++slot) {
      Pulse& pulse = pulses_[bar][slot];
      if (!pulse.active) continue;

      if (travelTimeMs_ == 0) {
        pulse.active = false;
        continue;
      }

      const int32_t lastPosition = LedConfig::ledsPerBar - 1;
      int32_t head = 0;
      int32_t tail = 0;
      if (growWhileMoving_) {
        // The head moves immediately. While held, the tail stays pinned at the
        // spawn end so every new part of the note visibly enters from the top.
        // On release, the tail detaches and follows at the same travel speed.
        const uint32_t headAge = context.nowMs - pulse.spawnedAt;
        const uint32_t tailAge = pulse.held
            ? 0
            : context.nowMs - pulse.releasedAt;
        const int32_t headDistance =
            (lastPosition * static_cast<int64_t>(headAge)) / travelTimeMs_;
        const int32_t tailDistance =
            (lastPosition * static_cast<int64_t>(tailAge)) / travelTimeMs_;
        head = reverse_ ? lastPosition - headDistance : headDistance;
        tail = reverse_ ? lastPosition - tailDistance : tailDistance;
      } else {
        // Holding builds at the spawn end. Release freezes the length and then
        // starts the completed note moving.
        const uint32_t heldDuration =
            (pulse.held ? context.nowMs : pulse.releasedAt) - pulse.spawnedAt;
        const int32_t bodyLength =
            1 + heldDuration / growthTimeMsPerPixel_;
        const uint32_t travelAge = pulse.held
            ? 0
            : context.nowMs - pulse.releasedAt;
        const int32_t travelDistance =
            (lastPosition * static_cast<int64_t>(travelAge)) / travelTimeMs_;
        tail = reverse_ ? lastPosition - travelDistance : travelDistance;
        head = reverse_ ? tail - (bodyLength - 1)
                        : tail + (bodyLength - 1);
      }

      const int32_t trailingEnd =
          reverse_ ? tail + trailLength_ : tail - trailLength_;
      if ((!pulse.held && reverse_ && trailingEnd < 0) ||
          (!pulse.held && !reverse_ && trailingEnd > lastPosition)) {
        pulse.active = false;
        continue;
      }

      const int32_t bodyStart = max<int32_t>(0, min(head, tail));
      const int32_t bodyEnd = min<int32_t>(lastPosition, max(head, tail));
      CRGB bodyColor = pulse.color;
      bodyColor.nscale8_video(maximumBrightness_);
      for (int32_t position = bodyStart; position <= bodyEnd; ++position) {
        panel.blendBarPixelByMaximum(bar, position, bodyColor);
      }

      for (uint8_t fade = 1; fade <= trailLength_; ++fade) {
        const int32_t position = reverse_ ? tail + fade : tail - fade;
        if (position < 0 || position > lastPosition) continue;
        const uint8_t brightness = static_cast<uint8_t>(
            (static_cast<uint16_t>(maximumBrightness_) *
             (trailLength_ + 1 - fade)) /
            (trailLength_ + 1));
        CRGB color = pulse.color;
        color.nscale8_video(brightness);
        panel.blendBarPixelByMaximum(bar, position, color);
      }
    }
  }
  return false;
}
