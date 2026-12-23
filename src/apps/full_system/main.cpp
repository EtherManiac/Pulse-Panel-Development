#include <Arduino.h>
#include "apps/full_system/gh_sync.h"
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
static void pollConsole() {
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
  const auto sync = stopMonitor.takeGhSyncCommand();
  if (sync.action != GhSyncCommand::None) systemRunner.handleGhSync(sync);
  if (stopMonitor.takePlaylistVisualToggle()) {
    systemRunner.togglePlaylistVisualSet();
  }
  if (const uint8_t number = stopMonitor.takePlaylistSelection()) {
    systemRunner.selectPlaylistVisual(number);
  }
}

void loop() {
  // Never overlap the core's synchronous console writes with an async TX.
  // Check commands between packets even if the log backlog stays nonempty.
  if (!ghSync.sending()) pollConsole();
  if (!stopMonitor.isStopped()) systemRunner.update();
  ghSync.service();
}
