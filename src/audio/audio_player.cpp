#include "audio/audio_player.h"
#include <SD.h>
#include <SPI.h>
#include "config/audio_config.h"
#include "config/pin_config.h"

AudioPlayer::AudioPlayer()
    : player_(Pins::mp3Reset, Pins::mp3CommandSelect, Pins::mp3DataSelect,
              Pins::mp3DataRequest, Pins::sdCardSelect) {}

bool AudioPlayer::begin() {
  pinMode(SS, OUTPUT);
  digitalWrite(SS, HIGH);
  pinMode(Pins::mp3CommandSelect, OUTPUT);
  pinMode(Pins::mp3DataSelect, OUTPUT);
  pinMode(Pins::sdCardSelect, OUTPUT);
  digitalWrite(Pins::mp3CommandSelect, HIGH);
  digitalWrite(Pins::mp3DataSelect, HIGH);
  digitalWrite(Pins::sdCardSelect, HIGH);
  if (!player_.begin()) return false;
  if (!SD.begin(Pins::sdCardSelect)) return false;
  player_.setVolume(AudioConfig::startupVolumeLeft, AudioConfig::startupVolumeRight);
  initialized_ = true;
  return true;
}

bool AudioPlayer::play(const char* filename) {
  if (!initialized_) return false;
  if (player_.playingMusic) player_.stopPlaying();
  return player_.startPlayingFile(filename);
}

void AudioPlayer::update() {
  // Playback remains cooperative so LED and control updates can run too.
  if (initialized_ && player_.playingMusic && player_.readyForData()) {
    player_.feedBuffer();
  }
}
void AudioPlayer::stop() {
  if (initialized_ && player_.playingMusic) player_.stopPlaying();
}
void AudioPlayer::setVolume(uint8_t left, uint8_t right) {
  if (initialized_) player_.setVolume(left, right);
}
bool AudioPlayer::isPlaying() const { return initialized_ && player_.playingMusic; }
