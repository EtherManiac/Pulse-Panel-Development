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
  serial_->println(F("Commands: t = A0/A2 9008 test, c = cancel, e = A0 EQ test + trace, x/off = stop, r = restart, gh dev on/off/status, a0 diag on/off/reset/status, a0 env trace on/off/status, a0 eq on/off/status, a0 eq trace on/off/status."));
}

bool SerialStopMonitor::update(bool untestedPlaylist) {
  if (!untestedPlaylist) numberLength_ = 0;
  if (serial_ == nullptr) return false;

  static constexpr char offCommand[] = "off";
  while (serial_->available() > 0) {
    const char received = static_cast<char>(serial_->read());
    const char lower = static_cast<char>(tolower(static_cast<unsigned char>(received)));

    // A numeric line belongs to the test catalogue until its terminator.
    // Discard malformed lines as a unit, including any embedded shortcuts.
    if (untestedPlaylist && !commandLength_ && !stopped_) {
      const bool end = lower == '\r' || lower == '\n';
      if (end && !numberLength_) {
        offMatchLength_ = 0;
        continue;
      }
      // Keep lone keys immediate, but don't execute the first character of
      // a pasted word such as "unknown" or "reset" as a shortcut.
      const int next = serial_->available() ? serial_->peek() : -1;
      const bool single = lower && strchr("texrcu", lower) &&
                          (next < 0 || next == '\r' || next == '\n');
      const bool command = single || lower == 'a' || lower == 'g' ||
                           lower == 'o' || (offMatchLength_ && lower == 'f');
      if (numberLength_ || !command) {
        if (offMatchLength_) numberLength_ = 3;
        offMatchLength_ = 0;
        if (end) {
          const bool valid = numberLength_ <= 2 && number_ >= 1;
          numberLength_ = 0;
          if (valid) {
            playlistSelection_ = number_;
            break;  // Dispatch before reading the next buffered command.
          }
          serial_->println(F("Enter a visual number from the test set."));
        } else if (numberLength_ >= 2 || lower < '0' || lower > '9' ||
                   (!numberLength_ && lower == '0')) {
          numberLength_ = 3;  // Invalid until CR/LF, even on very long lines.
        } else {
          number_ = (numberLength_ ? 10 * number_ : 0) + lower - '0';
          ++numberLength_;
        }
        continue;
      }
    }

    // Single-key shortcut for the paired diagnostic test. It starts on
    // the keypress, so a serial monitor does not require an additional Enter.
    // The longer a0 diag commands remain available for control/status actions.
    if (commandLength_ == 0 && (lower == 't' || lower == 'c')) {
      a0DiagnosticsCommand_ = lower == 't' ? A0DiagnosticsCommand::Enable
                                           : A0DiagnosticsCommand::Disable;
      a0DiagnosticsCommandPending_ = true;
      continue;
    }

    // Single-key shortcut for the complete Stage 2D band-analysis run.
    if (commandLength_ == 0 && lower == 'e') {
      a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandTest;
      a0DiagnosticsCommandPending_ = true;
      serial_->println(F("A0 EQ test command queued: ANALYSIS + TRACE + TEST"));
      continue;
    }

    if (commandLength_ > 0 || lower == 'g' || lower == 'a') {
      if (lower == '\n' || lower == '\r') {
        if (commandLength_ > 0) processCommand();
        commandLength_ = 0;
        commandBuffer_[0] = '\0';
        if (syncCommand_.action != GhSyncCommand::None) break;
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

    // Handle this after the line parser so the 'u' in "status" stays in it.
    if (lower == 'u') {
      playlistVisualTogglePending_ = true;
      offMatchLength_ = 0;
      break;  // The next byte may belong to a different section.
    }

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

uint8_t SerialStopMonitor::takePlaylistSelection() {
  const uint8_t selected = playlistSelection_;
  playlistSelection_ = 0;
  return selected;
}

bool SerialStopMonitor::takePlaylistVisualToggle() {
  const bool pending = playlistVisualTogglePending_;
  playlistVisualTogglePending_ = false;
  return pending;
}

bool SerialStopMonitor::takeGuitarHeroDevelopmentModeChange(bool& enabled) {
  if (!guitarHeroDevelopmentModeChanged_) return false;
  enabled = guitarHeroDevelopmentMode_;
  guitarHeroDevelopmentModeChanged_ = false;
  return true;
}

bool SerialStopMonitor::takeA0DiagnosticsCommand(
    A0DiagnosticsCommand& command) {
  if (!a0DiagnosticsCommandPending_) return false;
  command = a0DiagnosticsCommand_;
  a0DiagnosticsCommandPending_ = false;
  return true;
}

void SerialStopMonitor::processCommand() {
  if (strncmp(commandBuffer_, "gh_sync", 7) == 0) {
    syncCommand_.action = GhSyncCommand::Invalid;
    if (commandEquals(commandBuffer_, "gh_sync list")) {
      syncCommand_.action = GhSyncCommand::List;
    } else if (commandEquals(commandBuffer_, "gh_sync stop")) {
      syncCommand_.action = GhSyncCommand::Stop;
    } else if (strncmp(commandBuffer_, "gh_sync start ", 14) == 0) {
      const char* p = commandBuffer_ + 14;
      uint16_t number = 0;
      while (*p >= '0' && *p <= '9' && number < 256)
        number = number * 10 + (*p++ - '0');
      if (!*p && number && number < 256) {
        syncCommand_.song = number;
        syncCommand_.action = GhSyncCommand::Start;
      }
    }
  } else if (commandEquals(commandBuffer_, "gh dev on")) {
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
  } else if (commandEquals(commandBuffer_, "a0 diag on")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::Enable;
    a0DiagnosticsCommandPending_ = true;
  } else if (commandEquals(commandBuffer_, "a0 diag off")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::Disable;
    a0DiagnosticsCommandPending_ = true;
  } else if (commandEquals(commandBuffer_, "a0 diag reset")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::Reset;
    a0DiagnosticsCommandPending_ = true;
  } else if (commandEquals(commandBuffer_, "a0 diag status")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::Status;
    a0DiagnosticsCommandPending_ = true;
  } else if (commandEquals(commandBuffer_, "a0 env trace on")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::EnvelopeTraceOn;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 envelope trace command queued: ON"));
  } else if (commandEquals(commandBuffer_, "a0 env trace off")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::EnvelopeTraceOff;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 envelope trace command queued: OFF"));
  } else if (commandEquals(commandBuffer_, "a0 env trace status")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::EnvelopeTraceStatus;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 envelope trace command queued: STATUS"));
  } else if (commandEquals(commandBuffer_, "a0 eq on")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandAnalysisOn;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ analysis command queued: ON"));
  } else if (commandEquals(commandBuffer_, "a0 eq off")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandAnalysisOff;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ analysis command queued: OFF"));
  } else if (commandEquals(commandBuffer_, "a0 eq status")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandAnalysisStatus;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ analysis command queued: STATUS"));
  } else if (commandEquals(commandBuffer_, "a0 eq trace on")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandTraceOn;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ trace command queued: ON"));
  } else if (commandEquals(commandBuffer_, "a0 eq trace off")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandTraceOff;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ trace command queued: OFF"));
  } else if (commandEquals(commandBuffer_, "a0 eq trace status")) {
    a0DiagnosticsCommand_ = A0DiagnosticsCommand::BandTraceStatus;
    a0DiagnosticsCommandPending_ = true;
    serial_->println(F("A0 EQ trace command queued: STATUS"));
  }
}
