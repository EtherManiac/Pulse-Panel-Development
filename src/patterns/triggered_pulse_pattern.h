#pragma once
#include "patterns/pattern.h"

// Event-driven moving lights. Each trigger owns an independent pulse slot, so
// repeated and simultaneous button presses can coexist without resetting any
// pulse that is already travelling.
class TriggeredPulsePattern final : public Pattern {
 public:
  TriggeredPulsePattern(uint32_t travelTimeMs, uint8_t trailLength,
                        uint8_t maximumBrightness, bool reverse = false,
                        uint16_t growthTimeMsPerPixel = 100,
                        bool growWhileMoving = false);

  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
  bool beginHold(uint8_t bar, const CRGB& color, uint32_t nowMs);
  void endHold(uint8_t bar, uint32_t nowMs);
  // Convenience for a minimum-length pulse with no held duration.
  bool trigger(uint8_t bar, const CRGB& color, uint32_t nowMs);

 private:
  static constexpr uint8_t maxPulsesPerBar = 16;

  struct Pulse {
    uint32_t spawnedAt = 0;
    uint32_t releasedAt = 0;
    CRGB color = CRGB::Black;
    bool active = false;
    bool held = false;
  };

  uint32_t travelTimeMs_;
  uint8_t trailLength_;
  uint8_t maximumBrightness_;
  bool reverse_;
  uint16_t growthTimeMsPerPixel_;
  bool growWhileMoving_;
  Pulse pulses_[LedConfig::barCount][maxPulsesPerBar];
};
