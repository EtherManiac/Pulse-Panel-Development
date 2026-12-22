#pragma once
#include <Adafruit_VS1053.h>

class AudioPlayer {
 public:
  AudioPlayer();
  bool begin(bool initializeStorage = true);
  bool play(const char* filename);
  struct Bookmark {
    char name[13] = {};
    uint32_t position = 0;
    uint16_t seconds = 0;
    bool paused = false;
  };
  void bookmark(Bookmark& saved);
  bool resume(const Bookmark& saved);
  uint16_t volumeRegister();
  // Read-only drop samples stay open while Event Mode owns them. This
  // avoids SD.open's heap allocation and directory scans on every tap.
  struct Sample {
    File file;
    uint32_t offset = 0;
  };
  void prepareSample(Sample& sample, const char* filename);
  void playSample(Sample& sample);
  void update();
  void stop();
  void togglePause();
  void setVolume(uint8_t left, uint8_t right);
  bool isPlaying() const;
  bool isPaused();
  uint16_t playbackSeconds();
  bool configureGpioInput(uint8_t gpio);
  bool readGpio(uint8_t gpio, bool& high);
 private:
  Adafruit_VS1053_FilePlayer player_;
  Sample* sample_ = nullptr;
  bool codecInitialized_ = false;
  bool initialized_ = false;
};
