#pragma once
#include <Adafruit_VS1053.h>

class AudioPlayer {
 public:
  AudioPlayer();
  bool begin();
  bool play(const char* filename);
  void update();
  void stop();
  void setVolume(uint8_t left, uint8_t right);
  bool isPlaying() const;
 private:
  Adafruit_VS1053_FilePlayer player_;
  bool initialized_ = false;
};
