#pragma once

#include "config/eq_blend_config.h"

// All times advance with song playback. Unsigned differences tolerate
// microsecond wrap and pauses do not count as missed beats.
class EqBeatGrid final {
 public:
  void reset();
  void pause();
  bool sample(uint32_t nowUs, bool bassOnset, bool wideOnset,
              float combined, float display);
  float level() const { return held_; }
  float heightGain() const { return gain_; }
  float bpm() const { return periodUs_ ? 60000000.0f / periodUs_ : 0; }
  float confidence() const { return confidence_; }
  uint32_t stepUs() const { return stepUs_; }
  const char* source() const;

 private:
  struct Rhythm {
    static constexpr uint8_t capacity = 16;
    uint32_t peaks[capacity] = {};
    uint32_t anchorUs = 0, periodUs = 0;
    float confidence = 0;
    uint8_t count = 0;
    bool confirmed = false;
    void add(uint32_t nowUs);
    bool recent(uint32_t nowUs) const;
  };
  Rhythm bass_, wide_;
  const Rhythm* clock_ = nullptr;
  uint32_t periodUs_ = 0, stepUs_ = EqBlendConfig::fallbackStepUs;
  uint32_t nextUs_ = 0, lastTickUs_ = 0;
  float confidence_ = 0, pending_ = 0, held_ = 0;
  float gain_ = EqBlendConfig::initialHeightGain;
  bool running_ = false;

  void track(uint32_t nowUs);
};
