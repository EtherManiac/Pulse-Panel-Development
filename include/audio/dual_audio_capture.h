#pragma once

#include <stdint.h>

// One producer (the scan-complete ISR). The main loop only reads a finished
// window after its exclusive end, and arms the next one during a guard gap.
struct DualAudioCapture {
  struct Channel {
    uint64_t squares = 0;
    uint32_t sum = 0, belowSum = 0;
    uint16_t minimum = 4095, maximum = 0, low = 0, high = 0, below = 0;
    // Exact mean absolute deviation needs the mass below the final mean.
    // Keep individual bins near the measured bias and collapse the tails.
    static constexpr int bins = 256;
    int16_t base = 0;
    uint16_t histogram[bins] = {};

    void add(uint16_t x) {
      sum += x;
      squares += uint32_t(x) * x;
      if (x < minimum) minimum = x;
      if (x > maximum) maximum = x;
      if (x <= 16) ++low;
      if (x >= 4079) ++high;
      const int i = int(x) - base;
      if (i < 0) {
        ++below;
        belowSum += x;
      } else if (i < bins) ++histogram[i];
    }
  };

  struct Timing {
    uint32_t count = 0, first = 0, last = 0, maxGap = 0;
    void add(uint32_t us) {
      if (!count) first = us;
      else if (us - last > maxGap) maxGap = us - last;
      last = us;
      ++count;
    }
  };
  struct Window {
    Channel channel[2];
    Timing timing;
    uint32_t beginUs, endUs;
    uint16_t knobMin, knobMax;
  } window;
  volatile bool armed = false;
  uint32_t epochUs = 0;
  static constexpr uint32_t durationMs = 64000;
  Timing total;
  uint32_t maxScanUs = 0;
  uint64_t scanSumUs = 0;

  void accept(uint32_t timestamp, uint32_t scanUs, uint16_t a0,
              uint16_t a2, uint16_t knob) {
    const uint32_t t = timestamp - epochUs;
    if (t >= durationMs * 1000UL) return;
    total.add(t);
    scanSumUs += scanUs;
    if (scanUs > maxScanUs) maxScanUs = scanUs;
    if (!armed || t < window.beginUs || t >= window.endUs) return;
    if (!window.timing.count) {
      window.knobMin = window.knobMax = knob;
      if (window.channel[0].base == INT16_MIN) {
        window.channel[0].base = int(a0) - Channel::bins / 2;
        window.channel[1].base = int(a2) - Channel::bins / 2;
      }
    }
    if (knob < window.knobMin) window.knobMin = knob;
    if (knob > window.knobMax) window.knobMax = knob;
    window.timing.add(t);
    window.channel[0].add(a0);
    window.channel[1].add(a2);
  }
};
