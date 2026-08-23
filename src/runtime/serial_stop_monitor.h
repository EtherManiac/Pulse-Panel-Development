#pragma once
#include <Arduino.h>

// Cooperative software stop shared by every app. A stop leaves the firmware
// loaded but prevents further app updates. The restart command resets the MCU.
class SerialStopMonitor {
 public:
  void begin(Stream& serial = Serial);
  // Returns true exactly once, when a stop command is first recognized. This
  // continues polling while stopped so the restart command remains available.
  bool update();
  bool isStopped() const;

 private:
  Stream* serial_ = nullptr;
  bool stopped_ = false;
  bool stopWasReported_ = false;
  uint8_t offMatchLength_ = 0;
};
