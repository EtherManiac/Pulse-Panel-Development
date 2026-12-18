#include "patterns/interactive_events.h"

#include <math.h>

namespace Interactive {
namespace {
using namespace Ripple;
static_assert(maxRipples && impactMs && secondaryMs > impactMs &&
              fadeMs > secondaryMs && lifespanMs > fadeMs && backgroundFadeMs,
              "Check Ripple pool size and timings");

float unit(float value) { return value < 0 ? 0 : value > 1 ? 1 : value; }

float band(float offset, float width) {
  const float v = unit(1.0f - fabsf(offset) / width);
  return v * v * (3 - 2 * v);
}
}  // namespace

void RippleEvent::begin(uint32_t now) {
  for (Wave& wave : waves_) wave.active = false;
  next_ = 0;
  remaining_ = 0;
  pending_ = -1;
  lastPress_ = now;
  lastSample_ = now - retriggerMs;
}

void RippleEvent::press(uint32_t now) {
  // Draw without replacement. On a fresh round, skip the previous
  // round's final bar for the first draw only.
  if (!remaining_) {
    remaining_ = LedConfig::barCount;
    for (uint8_t i = 0; i < remaining_; ++i) bars_[i] = i;
  }
  const bool skipLast = remaining_ == LedConfig::barCount && lastBar_ < remaining_;
  uint8_t pick = random(remaining_ - (skipLast ? 1 : 0));
  if (skipLast && pick >= lastBar_) ++pick;
  const uint8_t bar = bars_[pick];
  bars_[pick] = bars_[--remaining_];
  lastBar_ = bar;

  waves_[next_] = {now, bar, true};
  next_ = (next_ + 1) % maxRipples;
  lastPress_ = now;
  pending_ = bar;
}

int8_t RippleEvent::takeSample(uint32_t now) {
  if (pending_ < 0 || now - lastSample_ < retriggerMs) return -1;
  const int8_t sample = pending_;
  pending_ = -1;
  lastSample_ = now;
  return sample;
}

bool RippleEvent::update(LedPanel& panel, uint32_t now) {
  const uint32_t idle = now - lastPress_;
  constexpr uint16_t fadeStart = inactivityMs > lifespanMs ? inactivityMs : lifespanMs;
  if (idle >= uint32_t(fadeStart) + backgroundFadeMs) {
    panel.clear();
    return true;
  }
  const uint8_t navy = backgroundBrightness *
      (1.0f - unit((float(idle) - fadeStart) / backgroundFadeMs));
  struct Front {
    float radius, intensity, secondary, flash;
    uint8_t bar;
  };
  Front fronts[maxRipples];
  uint8_t count = 0;
  for (Wave& wave : waves_) {
    if (!wave.active) continue;
    const uint32_t age = now - wave.born;
    if (age >= lifespanMs) {
      wave.active = false;
      continue;
    }
    const float decay = 1 - unit((float(age) - fadeMs) / (lifespanMs - fadeMs));
    fronts[count++] = {
        age * (speed * 0.001f), decay * (1 - 0.35f * unit(float(age) / fadeMs)),
        unit((float(age) - impactMs) / (secondaryMs - impactMs)),
        1 - unit(float(age) / impactMs), wave.bar};
  }
  // Every origin is on a bar at the same height. Reuse the five physical
  // distances for this row across all waves, even during a twelve-way overlap.
  for (uint8_t row = 0; row < LedConfig::ledsPerBar; ++row) {
    const float y = row - origin;
    for (uint8_t gap = 0; gap < LedConfig::barCount; ++gap) {
      panel.setBarPixel(gap, row, CRGB(0, navy / 3, navy));
    }
    if (!count) continue;
    for (uint8_t gap = 0; gap < LedConfig::barCount; ++gap) {
      const float x = gap * pitch;
      const float distance = sqrtf(x * x + y * y);
      for (uint8_t i = 0; i < count; ++i) {
        const Front& f = fronts[i];
        const float behind = f.radius - distance;
        if (behind < -primaryWidth || behind > secondarySpacing + 3 * secondaryWidth) continue;
        const float crest = band(behind, primaryWidth);
        const float echo = band(behind - secondarySpacing, secondaryWidth);
        const float glow = band(behind - secondarySpacing, 3 * secondaryWidth);
        const float weight = f.intensity * (crest + f.secondary * (0.45f * echo + 0.12f * glow));
        CRGB color = colors[f.bar];
        color.nscale8(uint8_t(255 * unit(weight)));
        if (f.flash > 0 && distance < 3) {
          color += CRGB(250, 255, 255).nscale8(uint8_t(255 * f.flash * band(distance, 3)));
        }
        // Saturating addition gives crossings a brighter shared crest.
        const int left = f.bar - gap, right = f.bar + gap;
        if (left >= 0) panel.setBarPixel(left, row, panel.barPixel(left, row) + color);
        if (gap && right < LedConfig::barCount) {
          panel.setBarPixel(right, row, panel.barPixel(right, row) + color);
        }
      }
    }
  }
  return false;
}
}  // namespace Interactive
