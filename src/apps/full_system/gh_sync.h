#pragma once

#include <stdint.h>

#include "config/guitar_hero_timing.h"

// One unattended run at a time. All times are in the ADC's micros() domain.
// A signed difference covers +/-35 minutes, including a uint32_t wrap.
class GhSync {
 public:
  bool active() const { return active_; }
  bool recording() const { return started_ && active_; }
  bool pending() const { return size_ || headers_ || result_; }
  bool sending() const;
  void service();
  bool begin(uint16_t track, GuitarHeroTiming timing);
  void preRoll(uint32_t nowMs);
  void beforePlay();
  void afterPlay(bool accepted, bool playing, uint32_t zeroMs);
  void audioService();
  void update(int32_t stageMs, uint16_t nextNote, uint8_t attenuation, bool playing);
  void finish(const char* reason);
  void reject(const char* reason);

 private:
  void line(const char* format, ...) __attribute__((format(printf, 2, 3)));
  int32_t elapsed(uint32_t when) const;
  int32_t chart(uint32_t when) const;
  void event(const char* name, uint32_t when);
  void windows(uint8_t attenuation);
  void footer();

  // The UART reads the prefix directly. Never move it while it is in flight.
  uint8_t queue_[352];
  const char* headers_ = nullptr;
  const char* result_ = nullptr;
  uint16_t size_ = 0, flight_ = 0;
  uint16_t session_ = 0;
  bool active_ = false, started_ = false, playing_ = false, divergent_ = false;
  uint32_t selectedUs_ = 0, preRollUs_ = 0, t0_ = 0, zeroUs_ = 0;
  GuitarHeroTiming timing_{};
  uint32_t lastService_ = 0, lastStatus_ = 0, lastFrame_ = 0;
  uint32_t maxServiceGap_ = 0, maxFrame_ = 0, maxGap_ = 0;
  uint32_t frames_ = 0, missed_ = 0, drops_ = 0, onsets_ = 0;
  uint32_t sequence_ = 0, initialInvalid_ = 0, invalid_ = 0, errors_ = 0;
  uint32_t lastSample_ = 0, hz_ = 0, endUs_ = 0, firstPlayingUs_ = 0;
  uint32_t bpm_ = 0, confidence_ = 0;
};

extern GhSync ghSync;
