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
  // Returns true once when a Guitar Hero development-mode command changes the
  // requested setting. The setting persists until explicitly changed or the
  // board is reset.
  bool takeGuitarHeroDevelopmentModeChange(bool& enabled);

 private:
  void processCommand();

  Stream* serial_ = nullptr;
  bool stopped_ = false;
  bool stopWasReported_ = false;
  uint8_t offMatchLength_ = 0;
  bool guitarHeroDevelopmentMode_ = false;
  bool guitarHeroDevelopmentModeChanged_ = false;
  char commandBuffer_[32] = {};
  uint8_t commandLength_ = 0;
};
