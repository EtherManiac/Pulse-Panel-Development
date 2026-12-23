#pragma once
#include <Arduino.h>

struct GhSyncCommand {
  enum Action : uint8_t { None, List, Start, Stop, Invalid } action = None;
  uint8_t song = 0;  // One-based menu number.
};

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
  bool update(bool untestedPlaylist = false);
  bool isStopped() const;
  // Returns true once when a Guitar Hero development-mode command changes the
  // requested setting. The setting persists until explicitly changed or the
  // board is reset.
  bool takeGuitarHeroDevelopmentModeChange(bool& enabled);
  bool takeA0DiagnosticsCommand(A0DiagnosticsCommand& command);
  GhSyncCommand takeGhSyncCommand() {
    const auto command = syncCommand_;
    syncCommand_ = {};
    return command;
  }
  bool takePlaylistVisualToggle();
  uint8_t takePlaylistSelection();

 private:
  void processCommand();
  GhSyncCommand syncCommand_;

  Stream* serial_ = nullptr;
  bool stopped_ = false;
  bool stopWasReported_ = false;
  uint8_t offMatchLength_ = 0;
  bool guitarHeroDevelopmentMode_ = false;
  bool guitarHeroDevelopmentModeChanged_ = false;
  A0DiagnosticsCommand a0DiagnosticsCommand_ = A0DiagnosticsCommand::Status;
  bool a0DiagnosticsCommandPending_ = false;
  bool playlistVisualTogglePending_ = false;
  uint8_t playlistSelection_ = 0;
  uint8_t numberLength_ = 0;
  uint8_t number_ = 0;
  char commandBuffer_[32] = {};
  uint8_t commandLength_ = 0;
};
