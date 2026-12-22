#include "audio/audio_player.h"
#include <SD.h>
#include <SPI.h>
#include "config/audio_config.h"
#include "config/pin_config.h"

namespace {
void printHex16(uint16_t value) {
  Serial.print(F("0x"));
  if (value < 0x1000) Serial.print('0');
  if (value < 0x0100) Serial.print('0');
  if (value < 0x0010) Serial.print('0');
  Serial.print(value, HEX);
}

void printVs1053Diagnostics(Adafruit_VS1053_FilePlayer& player) {
  Serial.println(F("VS1053 bus diagnostics:"));
  Serial.print(F("  DREQ (Arduino D3): "));
  Serial.println(digitalRead(Pins::mp3DataRequest) ? F("HIGH") : F("LOW"));
  Serial.println(F("  Four repeated SCI register samples:"));

  bool allZero = true;
  bool allOnes = true;
  bool stable = true;
  uint16_t firstStatus = 0;
  for (uint8_t attempt = 0; attempt < 4; ++attempt) {
    const uint16_t mode = player.sciRead(VS1053_REG_MODE);
    const uint16_t status = player.sciRead(VS1053_REG_STATUS);
    const uint16_t clock = player.sciRead(VS1053_REG_CLOCKF);
    const uint16_t volume = player.sciRead(VS1053_REG_VOLUME);
    if (attempt == 0) firstStatus = status;
    if (status != firstStatus) stable = false;
    allZero &= (mode == 0 && status == 0 && clock == 0 && volume == 0);
    allOnes &=
        (mode == 0xFFFF && status == 0xFFFF && clock == 0xFFFF && volume == 0xFFFF);

    Serial.print(F("    #"));
    Serial.print(attempt + 1);
    Serial.print(F(" MODE="));
    printHex16(mode);
    Serial.print(F(" STATUS="));
    printHex16(status);
    Serial.print(F(" CLOCKF="));
    printHex16(clock);
    Serial.print(F(" VOLUME="));
    printHex16(volume);
    Serial.println();
  }

  const uint8_t version = (firstStatus >> 4) & 0x0F;
  Serial.print(F("  STATUS version field: "));
  Serial.println(version);
  if (digitalRead(Pins::mp3DataRequest) == LOW) {
    Serial.println(F("  Diagnosis: DREQ is LOW; check shield power, RESET, and D3 wiring."));
  }
  if (allZero) {
    Serial.println(F("  Diagnosis: SPI reads are stuck LOW; check MISO, SCK, MCS/D7, power, and RESET."));
  } else if (allOnes) {
    Serial.println(F("  Diagnosis: SPI reads are stuck HIGH/open; check MISO, SCK, MOSI, and MCS/D7."));
  } else if (!stable) {
    Serial.println(F("  Diagnosis: SPI reads are unstable; check cable orientation, continuity, and ground."));
  } else if (version != 4) {
    Serial.println(F("  Diagnosis: SPI responds consistently, but not with the expected VS1053B identity."));
  }
  Serial.println(F("  Note: software cannot uniquely distinguish MOSI from SCK without a logic analyzer."));
}
}  // namespace

AudioPlayer::AudioPlayer()
    : player_(Pins::mp3Reset, Pins::mp3CommandSelect, Pins::mp3DataSelect,
              Pins::mp3DataRequest, Pins::sdCardSelect) {}

bool AudioPlayer::begin(bool initializeStorage) {
  pinMode(Pins::mp3CommandSelect, OUTPUT);
  pinMode(Pins::mp3DataSelect, OUTPUT);
  pinMode(Pins::sdCardSelect, OUTPUT);
  digitalWrite(Pins::mp3CommandSelect, HIGH);
  digitalWrite(Pins::mp3DataSelect, HIGH);
  digitalWrite(Pins::sdCardSelect, HIGH);
  Serial.println(F("Initializing VS1053..."));
  if (!player_.begin()) {
    Serial.println(F("ERROR: VS1053 communication failed"));
    printVs1053Diagnostics(player_);
    return false;
  }
  Serial.println(F("VS1053 ready"));
  codecInitialized_ = true;

  if (!initializeStorage) return true;

  Serial.println(F("Initializing SD card..."));
  if (!SD.begin(Pins::sdCardSelect)) {
    Serial.println(F("ERROR: SD card initialization failed"));
    return false;
  }
  Serial.println(F("SD card ready"));
  player_.setVolume(AudioConfig::startupVolumeLeft, AudioConfig::startupVolumeRight);
  initialized_ = true;
  return true;
}

bool AudioPlayer::play(const char* filename) {
  if (!initialized_) return false;
  stop();
  return player_.startPlayingFile(filename);
}

void AudioPlayer::bookmark(Bookmark& saved) {
  if (!initialized_ || !player_.currentTrack) return;
  snprintf(saved.name, sizeof(saved.name), "%s", player_.currentTrack.name());
  saved.position = player_.currentTrack.position();
  saved.seconds = player_.decodeTime();
  saved.paused = player_.paused();
}

bool AudioPlayer::resume(const Bookmark& saved) {
  if (!saved.name[0]) return true;
  if (!initialized_) return false;
  stop();
  // Resume at the SD read cursor. The VS1053 cannot recover its previous
  // compressed-data buffer, so the decoder will resync at the next frame.
  player_.currentTrack = SD.open(saved.name);
  if (!player_.currentTrack || !player_.currentTrack.seek(saved.position)) {
    player_.currentTrack.close();
    return false;
  }
  player_.sciWrite(VS1053_REG_MODE, VS1053_MODE_SM_LINE1 |
                   VS1053_MODE_SM_SDINEW | VS1053_MODE_SM_LAYER12);
  player_.sciWrite(VS1053_REG_WRAMADDR, 0x1e29);
  player_.sciWrite(VS1053_REG_WRAM, 0);
  player_.sciWrite(VS1053_REG_DECODETIME, saved.seconds);
  player_.sciWrite(VS1053_REG_DECODETIME, saved.seconds);
  player_.playingMusic = !saved.paused;
  update();
  return true;
}

uint16_t AudioPlayer::volumeRegister() {
  return initialized_ ? player_.sciRead(VS1053_REG_VOLUME) : 0xffff;
}

void AudioPlayer::prepareSample(Sample& sample, const char* filename) {
  if (!initialized_) return;
  sample.file = SD.open(filename);
  if (sample.file) sample.offset = player_.mp3_ID3Jumper(sample.file);
}

void AudioPlayer::playSample(Sample& sample) {
  if (!initialized_) return;
  stop();
  if (!sample.file || !sample.file.seek(sample.offset)) return;
  // Same decoder reset and resync as startPlayingFile, without its DREQ
  // wait or blocking initial fill. Never give FilePlayer ownership of
  // these handles as stopPlaying and EOF close its currentTrack.
  player_.sciWrite(VS1053_REG_MODE, VS1053_MODE_SM_LINE1 |
                   VS1053_MODE_SM_SDINEW | VS1053_MODE_SM_LAYER12);
  player_.sciWrite(VS1053_REG_WRAMADDR, 0x1e29);
  player_.sciWrite(VS1053_REG_WRAM, 0);
  player_.sciWrite(VS1053_REG_DECODETIME, 0);
  player_.sciWrite(VS1053_REG_DECODETIME, 0);
  sample_ = &sample;
  update();
}

void AudioPlayer::update() {
  if (sample_) {
    uint8_t data[VS1053_DATABUFFERLEN];
    // Up to 1024 bytes per service pass. Yield immediately if DREQ is low.
    for (uint8_t i = 0; i < 32 && player_.readyForData(); ++i) {
      const int count = sample_->file.read(data, sizeof(data));
      if (count <= 0) {
        sample_ = nullptr;
        break;
      }
      player_.playData(data, count);
    }
    return;
  }
  // Playback remains cooperative so LED and control updates can run too.
  if (initialized_ && player_.playingMusic && player_.readyForData()) {
    player_.feedBuffer();
  }
}
void AudioPlayer::stop() {
  if (initialized_ && (sample_ || player_.playingMusic || player_.paused())) {
    sample_ = nullptr;
    player_.stopPlaying();
  }
}
void AudioPlayer::togglePause() {
  if (!initialized_) return;
  if (player_.playingMusic) {
    player_.pausePlaying(true);
  } else if (player_.paused()) {
    player_.pausePlaying(false);
  }
}
void AudioPlayer::setVolume(uint8_t left, uint8_t right) {
  if (initialized_) player_.setVolume(left, right);
}
bool AudioPlayer::isPlaying() const {
  return initialized_ && (sample_ || player_.playingMusic);
}
bool AudioPlayer::isPaused() { return initialized_ && player_.paused(); }
uint16_t AudioPlayer::playbackSeconds() {
  if (!initialized_ || (!player_.playingMusic && !player_.paused())) return 0;
  return player_.decodeTime();
}

bool AudioPlayer::configureGpioInput(uint8_t gpio) {
  if (!codecInitialized_) return false;
  player_.GPIO_pinMode(gpio, INPUT);
  return true;
}

bool AudioPlayer::readGpio(uint8_t gpio, bool& high) {
  if (!codecInitialized_) return false;
  high = player_.GPIO_digitalRead(gpio);
  return true;
}
