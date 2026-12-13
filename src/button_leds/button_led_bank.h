#pragma once
#include <Arduino.h>

enum class ButtonLed : uint8_t {
  Event = 0,
  Previous,
  PausePlay,
  Next,
  Mode,
};

// Five ordinary, active-high LEDs. Unlike the addressable panel, changes take
// effect immediately, but the cached mask avoids unnecessary GPIO writes.
class ButtonLedBank {
 public:
  static constexpr uint8_t ledCount = 5;
  static constexpr uint8_t allLedsMask = (1U << ledCount) - 1U;

  void begin();
  void clear();
  void set(ButtonLed led, bool on);
  void setMask(uint8_t mask);
  void setSuppressed(bool suppressed);
  bool suppressed() const;
  uint8_t mask() const;

 private:
  uint8_t mask_ = 0;
  bool initialized_ = false;
  bool suppressed_ = false;
};
