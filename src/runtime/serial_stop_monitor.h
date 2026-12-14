#pragma once
#include <Arduino.h>

enum class A0DiagnosticsCommand : uint8_t {
  Enable,
  Disable,
  Reset,
  Status,
  EnvelopeTraceOn,
  EnvelopeTraceOff,
  EnvelopeTraceStatus,
  BandAnalysisOn,
  BandAnalysisOff,
  BandAnalysisStatus,
  BandTraceOn,
  BandTraceOff,
  BandTraceStatus,
  BandTest,
};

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
  bool takeA0DiagnosticsCommand(A0DiagnosticsCommand& command);

 private:
  void processCommand();

  Stream* serial_ = nullptr;
  bool stopped_ = false;
  bool stopWasReported_ = false;
  uint8_t offMatchLength_ = 0;
  bool guitarHeroDevelopmentMode_ = false;
  bool guitarHeroDevelopmentModeChanged_ = false;
  A0DiagnosticsCommand a0DiagnosticsCommand_ = A0DiagnosticsCommand::Status;
  bool a0DiagnosticsCommandPending_ = false;
  char commandBuffer_[32] = {};
  uint8_t commandLength_ = 0;
};
