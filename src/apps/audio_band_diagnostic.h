#pragma once

#include "audio/dual_audio_capture.h"
#include "runtime/app_context.h"

class AudioLevelMeterPattern;

// Allocated once for a test. Only the capture member is visible to ADC0.
class AudioBandDiagnostic final {
 public:
  bool begin(AppContext& context, AudioLevelMeterPattern& meter);
  bool update(AppContext& context, AudioLevelMeterPattern& meter);
  void finish(AppContext& context, AudioLevelMeterPattern& meter, bool leaving);
  void cancel() { error_ = "cancelled"; }
  bool cancelled() const { return error_ != nullptr; }
  void status();

 private:
  class Csv final : public Print {
   public:
    size_t write(uint8_t byte) override;
    void service();
    void flushBounded();
    bool pending() const { return header_ || sent_ < size_; }
    void headers();
    template<class T> void field(T v) { print(','); print(v); }
    void field(float v) { print(','); if (isfinite(v)) print(v, 5); }
    uint32_t blocked = 0, lostBytes = 0;
   private:
    const char* header_ = nullptr;
    uint16_t left_ = 0, size_ = 0, sent_ = 0;
    char data_[1152];
  } csv_;

  struct Counters {
    uint32_t ticks, dropped, errors, published, incomplete, overwritten;
  } baseline_;
  struct Result {
    float raw, corrected;
    bool valid, outOfBand;
  } results_[2][3] = {};
  struct Processing {
    float envelope, reference, normalized, display;
    uint32_t lastTransient;
    uint16_t transients;
    bool available;
  } processing_ = {};
  struct SavedTrack {
    uint8_t history[64];
    uint16_t histogram[64];
    uint16_t count, index;
    uint8_t decimation;
    uint32_t start, update;
    bool learning, hasReference;
    float reference, envelope, volumeEnvelope;
  } saved_;

  DualAudioCapture capture_{};
  AudioPlayer::Bookmark bookmark_;
  uint8_t savedAttenuation_ = 0, attenuation_ = 0, step_ = 0;
  uint8_t missing_ = 0, incomplete_ = 0;
  uint32_t lastCheckUs_ = 0;
  uint16_t volumeChecks_ = 0;
  float noise_[2] = {}, bias_[2] = {};
  bool noiseValid_[2] = {};
  const char* error_ = nullptr;
  void armWindow();
  void reportWindow();
  void reportChannel(uint8_t ch, bool timingValid, bool outOfBand);
  void reportComparison();
  void reportLinearity(uint8_t ch);
  void reportAcquisition(AudioLevelMeterPattern& meter);
  bool verifyVolume(AudioPlayer& audio);
  void saveMeter(AudioLevelMeterPattern& meter);
  void restoreMeter(AudioLevelMeterPattern& meter);
};
