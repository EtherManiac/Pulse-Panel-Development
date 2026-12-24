#pragma once

#include <stdint.h>

// App 4 only. Every chart uses the same playback clock, including GH_SYNC.
struct GuitarHeroTiming {
  static constexpr uint16_t scaleDenominator = 10000;
  static constexpr uint16_t globalScaleNumerator = 9982;
  // Positive delays chart zero from the full-track play call. The old
  // frame-based offset included the time spent rendering the last LEDs.
  static constexpr int16_t audioStartLatencyMs = 0;
  static constexpr int16_t globalSyncOffsetMs = 145;
  static constexpr int16_t chartOriginOffsetMs =
      audioStartLatencyMs + globalSyncOffsetMs;

  // Increase to make Everlong arrive later at the targets. Zero removes the delay.
  static constexpr int16_t everlongDelayMs = 25;

  uint16_t songScaleNumerator = scaleDenominator;
  int16_t songDelayMs = 0;

  constexpr int effectiveOriginOffsetMs() const {
    return chartOriginOffsetMs + songDelayMs;
  }

  // Divide signed absolute elapsed time by both scales in one operation.
  // Even INT32_MIN * 10000 * 10000 fits in int64_t. Round once, symmetrically
  // during pre-roll. GH_SYNC supplies microseconds to preserve window centers.
  int32_t chartMs(int32_t elapsed, uint16_t ticksPerMs = 1) const {
    const int64_t dividend = int64_t(elapsed) * scaleDenominator * scaleDenominator;
    const int64_t divisor = int64_t(globalScaleNumerator) *
                            (songScaleNumerator ? songScaleNumerator : scaleDenominator) *
                            ticksPerMs;
    return static_cast<int32_t>(
        (dividend + (elapsed < 0 ? -divisor : divisor) / 2) / divisor);
  }
};
