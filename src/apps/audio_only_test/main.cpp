#include <Arduino.h>
#include "audio/audio_player.h"
#include "config/audio_config.h"

namespace { AudioPlayer audio; }
void setup() {
  Serial.begin(115200);
  delay(200);
  if (!audio.begin()) {
    Serial.println(F("ERROR: VS1053 or SD card initialization failed"));
    return;
  }
  Serial.print(F("Playing hardware test track: "));
  Serial.println(AudioConfig::hardwareTestTrack);
  if (!audio.play(AudioConfig::hardwareTestTrack)) {
    Serial.println(F("ERROR: Could not start 0001.mp3"));
  }
}
void loop() { audio.update(); }
