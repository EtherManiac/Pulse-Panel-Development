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
  if (stopMonitor.isStopped()) return;
  systemRunner.update();
}
