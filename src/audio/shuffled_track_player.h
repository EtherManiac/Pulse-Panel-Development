#pragma once
#include <Arduino.h>
#include "audio/audio_player.h"
#include "config/audio_config.h"

// Non-blocking migration of the old Fisher-Yates playback loop. Every track is
// played once per pass, then the order is reshuffled for the next pass.
class ShuffledTrackPlayer {
 public:
  bool begin(AudioPlayer& player, uint16_t trackCount);
  void update();
  void next();
  void previous();
  void togglePause();
  bool restartCurrentTrack();
  uint32_t trackSerial() const { return trackSerial_; }
 private:
  void shuffleOrder();
  bool startNextTrack();
  void formatFilename(char* output, size_t outputLength, uint16_t trackNumber);
  AudioPlayer* player_ = nullptr;
  uint16_t order_[AudioConfig::maximumSupportedTracks];
  uint16_t trackCount_ = 0;
  uint16_t nextIndex_ = 0;
  uint32_t trackSerial_ = 0;
};
