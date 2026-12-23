#include <Arduino.h>
#include "runtime/serial_stop_monitor.h"
#include "system/full_system.h"
namespace {
FullSystem systemRunner;
SerialStopMonitor stopMonitor;
}
void setup() {
  systemRunner.begin();
  stopMonitor.begin();
}
void loop() {
  if (stopMonitor.update(systemRunner.untestedPlaylistActive())) systemRunner.stop();
  bool guitarHeroDevelopmentMode = false;
  if (stopMonitor.takeGuitarHeroDevelopmentModeChange(
          guitarHeroDevelopmentMode)) {
    systemRunner.setGuitarHeroDevelopmentMode(guitarHeroDevelopmentMode);
  }
  A0DiagnosticsCommand a0DiagnosticsCommand;
  if (stopMonitor.takeA0DiagnosticsCommand(a0DiagnosticsCommand)) {
    systemRunner.handleA0DiagnosticsCommand(a0DiagnosticsCommand);
  }
  if (stopMonitor.isStopped()) return;
  if (stopMonitor.takePlaylistVisualToggle()) {
    systemRunner.togglePlaylistVisualSet();
  }
  if (const uint8_t number = stopMonitor.takePlaylistSelection()) {
    systemRunner.selectPlaylistVisual(number);
  }
  systemRunner.update();
}
