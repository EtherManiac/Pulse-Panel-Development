#pragma once

#include <stdint.h>

// Small, diagnostic-only streaming analysis of chronological A0 samples.
// This class has no Arduino dependency so its coefficient and signal-path
// behavior can also be exercised by a host-side deterministic test.
class A0BandAnalysis final {
 public:
  static constexpr uint8_t bandCount = 5;
  static constexpr uint16_t samplesPerWindow = 256;

  struct Window {
    uint32_t firstSequence = 0;
    uint32_t lastSequence = 0;
    uint16_t sampleCount = 0;
    uint8_t valid = 0;
    float broadbandRms = 0.0f;
    float rms[bandCount] = {};
  };

  A0BandAnalysis();
  void reset();
  bool process(uint16_t raw, uint32_t sequence, uint32_t timestampUs,
               Window& completed);
  uint32_t sequenceGaps() const { return sequenceGaps_; }
  uint32_t timestampGaps() const { return timestampGaps_; }

 private:
  struct Biquad {
    float b0 = 0.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
    float x1 = 0.0f;
    float x2 = 0.0f;
    float y1 = 0.0f;
    float y2 = 0.0f;
    float process(float input);
  };

  void configureFilters();
  void resetSignalState();

  Biquad filters_[bandCount];
  float previousInput_ = 0.0f;
  float dcBlockerState_ = 0.0f;
  float sumSquares_[bandCount] = {};
  float broadbandSumSquares_ = 0.0f;
  uint16_t sampleCount_ = 0;
  uint32_t firstSequence_ = 0;
  uint32_t lastSequence_ = 0;
  uint32_t previousSequence_ = 0;
  uint32_t previousTimestampUs_ = 0;
  uint16_t warmupSamples_ = 0;
  uint32_t sequenceGaps_ = 0;
  uint32_t timestampGaps_ = 0;
};
