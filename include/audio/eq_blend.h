#pragma once

#include "audio/eq_beat_grid.h"
#include "types/audio_state.h"

// Playback DSP runs on paired summaries in the foreground, never in an ISR.
class EqBlend final {
 public:
  void startTrack(uint32_t nowUs, bool announce = true);
  void resync(uint32_t nowUs) { lastUs_ = nowUs; }
  float process(uint32_t sampleUs, bool playing, float compensation,
                float mean0, float rms0, float mean2, float rms2, float display,
                MusicAnalysis& music);
  void serviceLog(float display);
  void finishLog();
  float level() const { return grid_.level(); }
  float heightGain() const { return grid_.heightGain(); }
  // Drop unsent EQ console messages when a different logger owns the port.
  void discardLog() {
    length_ = offset_ = 0;
    decisionPending_ = mixPending_ = verboseDue_ = tempoDue_ = false;
  }
  bool targetUpdated() const { return targetUpdated_; }

 private:
  enum class Preference : uint8_t { Balanced, Bass, Wideband };

  struct Bucket {
    float sum = 0, squares = 0, peak = 0, evidence = 0;
    uint16_t samples = 0, onsets = 0;
    void add(const Bucket& other);
  };
  struct Input {
    float dc = 2048, rms = 0, noisePower = 0, averagePower = 0;
    float envelope = 0, reference = 0, normalized = 0, score = 0;
    uint32_t lastOnsetMs = 0;
    bool learned = false;
    Bucket history[EqBlendConfig::evaluationBuckets];
    void reset(const EqBlendConfig::Channel& cfg);
    void measure(const EqBlendConfig::Channel& cfg, float mean, float raw,
                 float gain, float dtMs, bool playing, bool learnNoise,
                 uint32_t elapsedMs, uint8_t bucket);
    bool evaluate(uint8_t latest);
  };
  Input bass_, wide_;
  float current_ = EqBlendConfig::balancedA0;
  float target_ = EqBlendConfig::balancedA0;
  float from_ = EqBlendConfig::balancedA0;
  float combined_ = 0;
  Preference preference_ = Preference::Balanced;
  Preference candidate_ = Preference::Balanced;
  uint8_t votes_ = 0, bucket_ = 0;
  uint32_t lastUs_ = 0, elapsedMs_ = 0, remainderUs_ = 0;
  uint32_t decisionMs_ = 0, evaluationMs_ = 0, idleMs_ = 0;
  bool verboseDue_ = false;
  char line_[208];
  uint8_t length_ = 0, offset_ = 0;

  EqBeatGrid grid_;
  uint32_t tempoReportMs_ = 0;
  bool tempoDue_ = false, targetUpdated_ = false;

  Preference previous_ = Preference::Balanced;
  bool decisionPending_ = false;
  bool mixPending_ = false;
  bool mixLocked_ = false;
  uint32_t mixMs_ = 0;
  void evaluate();
  void prepareChange();
  static const char* name(Preference preference);
  void report(Preference previous, const char* reason);
};
