#include "runtime/serial_stop_monitor.h"
#include <ctype.h>
#include <string.h>

namespace {
bool commandEquals(const char* actual, const char* expected) {
  while (*actual != '\0' || *expected != '\0') {
    while (*actual == ' ' || *actual == '\t') ++actual;
    while (*expected == ' ' || *expected == '\t') ++expected;
    const char actualChar = static_cast<char>(
        tolower(static_cast<unsigned char>(*actual)));
    const char expectedChar = static_cast<char>(
        tolower(static_cast<unsigned char>(*expected)));
    if (actualChar != expectedChar) return false;
    if (*actual != '\0') ++actual;
    if (*expected != '\0') ++expected;
  }
  return true;
}
}  // namespace

void SerialStopMonitor::begin(Stream& serial) {
  serial_ = &serial;
  serial_->println(F("Commands: x/off = stop; r = restart; gh dev on/off/status."));
}

bool SerialStopMonitor::update() {
  if (serial_ == nullptr) return false;

  static constexpr char offCommand[] = "off";
  while (serial_->available() > 0) {
    const char received = static_cast<char>(serial_->read());
    const char lower = static_cast<char>(tolower(static_cast<unsigned char>(received)));

    if (commandLength_ > 0 || lower == 'g') {
      if (lower == '\n' || lower == '\r') {
        if (commandLength_ > 0) processCommand();
        commandLength_ = 0;
        commandBuffer_[0] = '\0';
      } else if (commandLength_ < sizeof(commandBuffer_) - 1U) {
        commandBuffer_[commandLength_++] = lower;
        commandBuffer_[commandLength_] = '\0';
      }
      continue;
    }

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

bool SerialStopMonitor::takeGuitarHeroDevelopmentModeChange(bool& enabled) {
  if (!guitarHeroDevelopmentModeChanged_) return false;
  enabled = guitarHeroDevelopmentMode_;
  guitarHeroDevelopmentModeChanged_ = false;
  return true;
}

void SerialStopMonitor::processCommand() {
  if (commandEquals(commandBuffer_, "gh dev on")) {
    guitarHeroDevelopmentMode_ = true;
    guitarHeroDevelopmentModeChanged_ = true;
    serial_->println(F("Guitar Hero development mode: ON (song failure disabled)"));
  } else if (commandEquals(commandBuffer_, "gh dev off")) {
    guitarHeroDevelopmentMode_ = false;
    guitarHeroDevelopmentModeChanged_ = true;
    serial_->println(F("Guitar Hero development mode: OFF"));
  } else if (commandEquals(commandBuffer_, "gh dev status")) {
    serial_->print(F("Guitar Hero development mode: "));
    serial_->println(guitarHeroDevelopmentMode_ ? F("ON") : F("OFF"));
  }
}
