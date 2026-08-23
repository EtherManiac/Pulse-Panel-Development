#include "patterns/moving_light_pattern.h"

MovingLightPattern::MovingLightPattern(CRGB color, uint32_t travelTimeMs,
                                       uint32_t spawnIntervalMs, uint8_t trailLength,
                                       uint8_t maximumHeads, uint8_t maximumBrightness,
                                       bool reverse, bool oneShot, uint8_t barMask)
    : color_(color), travelTimeMs_(travelTimeMs), spawnIntervalMs_(spawnIntervalMs),
      trailLength_(trailLength), maximumHeads_(min(maximumHeads, maxStoredHeads)),
      maximumBrightness_(maximumBrightness), reverse_(reverse), oneShot_(oneShot),
      barMask_(barMask) {}

void MovingLightPattern::begin(LedPanel& panel, const VisualContext& context) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    states_[bar] = BarState{};
    states_[bar].lastSpawnMs = context.nowMs - spawnIntervalMs_;
    if (barMask_ & (1U << bar)) panel.fillBar(bar, CRGB::Black);
  }
}

bool MovingLightPattern::update(LedPanel& panel, const VisualContext& context) {
  if (travelTimeMs_ == 0 || maximumHeads_ == 0) return false;
  bool allSelectedBarsComplete = true;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (barMask_ & (1U << bar)) {
      allSelectedBarsComplete &= renderBar(panel, bar, context.nowMs);
    }
  }
  return oneShot_ && allSelectedBarsComplete;
}

bool MovingLightPattern::renderBar(LedPanel& panel, uint8_t bar, uint32_t nowMs) {
  BarState& state = states_[bar];
  const bool maySpawn = !oneShot_ || state.totalHeadsSpawned < maximumHeads_;
  if (maySpawn && nowMs - state.lastSpawnMs >= spawnIntervalMs_) {
    for (uint8_t i = 0; i < maximumHeads_; ++i) {
      if (state.spawnedAt[i] == 0) {
        state.spawnedAt[i] = nowMs == 0 ? 1 : nowMs;
        state.lastSpawnMs = nowMs;
        ++state.totalHeadsSpawned;
        break;
      }
    }
  }

  panel.fillBar(bar, CRGB::Black);
  const uint32_t tailTimeMs = (travelTimeMs_ * trailLength_) / LedConfig::ledsPerBar;
  for (uint8_t head = 0; head < maximumHeads_; ++head) {
    const uint32_t spawnedAt = state.spawnedAt[head];
    if (spawnedAt == 0) continue;
    const uint32_t age = nowMs - spawnedAt;
    if (age > travelTimeMs_ + tailTimeMs) {
      state.spawnedAt[head] = 0;
      continue;
    }

    int16_t position = static_cast<int16_t>(
        (static_cast<uint32_t>(LedConfig::ledsPerBar - 1) * age) / travelTimeMs_);
    if (reverse_) position = LedConfig::ledsPerBar - 1 - position;

    for (uint8_t tail = 0; tail <= trailLength_; ++tail) {
      const int16_t pixel = reverse_ ? position + tail : position - tail;
      if (pixel < 0 || pixel >= static_cast<int16_t>(LedConfig::ledsPerBar)) continue;
      const uint8_t brightness = trailLength_ == 0
          ? maximumBrightness_
          : static_cast<uint8_t>((static_cast<uint16_t>(maximumBrightness_) *
                                  (trailLength_ + 1 - tail)) / (trailLength_ + 1));
      CRGB scaled = color_;
      scaled.nscale8_video(brightness);
      panel.blendBarPixelByMaximum(bar, pixel, scaled);
    }
  }

  if (!oneShot_) return false;
  if (state.totalHeadsSpawned < maximumHeads_) return false;
  for (uint8_t head = 0; head < maximumHeads_; ++head) {
    if (state.spawnedAt[head] != 0) return false;
  }
  return true;
}
