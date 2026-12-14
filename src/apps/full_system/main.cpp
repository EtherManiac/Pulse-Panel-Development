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
  if (stopMonitor.update()) systemRunner.stop();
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
  systemRunner.update();
}
