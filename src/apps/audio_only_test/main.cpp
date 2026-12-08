#include <Arduino.h>
#include "audio/audio_player.h"
#include "config/audio_config.h"
#include "runtime/serial_stop_monitor.h"

namespace {
AudioPlayer audio;
SerialStopMonitor stopMonitor;
}
void setup() {
  Serial.begin(115200);
  delay(200);
  stopMonitor.begin();
  if (!audio.begin()) {
    Serial.println(F("Audio test stopped during initialization"));
    return;
  }
  Serial.print(F("Playing hardware test track: "));
  Serial.println(AudioConfig::hardwareTestTrack);
  if (!audio.play(AudioConfig::hardwareTestTrack)) {
    Serial.println(F("ERROR: Could not start 9999.mp3"));
  }
}
void loop() {
  if (stopMonitor.update()) audio.stop();
  if (stopMonitor.isStopped()) return;
  audio.update();
}
