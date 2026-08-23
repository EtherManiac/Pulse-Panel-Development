#pragma once
#include "patterns/pattern.h"

// Migrated from LED_CONTROLLER_copy_EQ. It is an amplitude/envelope meter,
// not a frequency-band equalizer, so the new name describes its behavior.
class AudioLevelMeterPattern final : public Pattern {
 public:
  explicit AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
 private:
  CRGB colorForHeight(uint16_t position) const;
  uint8_t analogPin_;
  uint8_t barMask_;
  float dcEstimate_ = 512.0f;
  float envelope_ = 0.0f;
  float peak_ = 80.0f;
  float lastBeatValue_ = 0.0f;
  uint32_t lastSampleUs_ = 0;
  uint32_t lastBeatMs_ = 0;
  uint8_t maximumHeight_[LedConfig::barCount] = {60, 60, 60, 60, 60};
};
