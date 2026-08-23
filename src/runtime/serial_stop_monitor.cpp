#include "runtime/serial_stop_monitor.h"
#include <ctype.h>

void SerialStopMonitor::begin(Stream& serial) {
  serial_ = &serial;
  serial_->println(F("Commands: x or off = stop app; r = restart app."));
}

bool SerialStopMonitor::update() {
  if (serial_ == nullptr) return false;

  static constexpr char offCommand[] = "off";
  while (serial_->available() > 0) {
    const char received = static_cast<char>(serial_->read());
    const char lower = static_cast<char>(tolower(static_cast<unsigned char>(received)));
    if (lower == 'r') {
      serial_->println(F("Restart command received. Resetting board..."));
      serial_->flush();
      delay(50);
      NVIC_SystemReset();
    }
    if (stopped_) continue;

    if (lower == 'x') {
      stopped_ = true;
      break;
    }

    if (lower == offCommand[offMatchLength_]) {
      ++offMatchLength_;
      if (offMatchLength_ == 3) {
        stopped_ = true;
        break;
      }
    } else {
      offMatchLength_ = lower == 'o' ? 1 : 0;
    }
  }

  if (!stopped_ || stopWasReported_) return false;
  stopWasReported_ = true;
  serial_->println(F("Stop command received. App is idle; send r to restart."));
  return true;
}

bool SerialStopMonitor::isStopped() const { return stopped_; }
