#pragma once
#include <stdint.h>

// Opt-in, read-only data for music visuals. Levels are normalized before
// the Equalizer's display gain. Pulses last one update, even if two ADC
// windows are consumed together. A subdivision is not a whole beat.
struct MusicAnalysis {
  float level = 0;
  float bassLevel = 0;
  float widebandLevel = 0;
  float bassMix = 0;
  float bpm = 0;  // Zero until the beat grid locks.
  float confidence = 0;
  bool valid = false;
  bool mixLocked = false;
  bool bassOnset = false;
  bool widebandOnset = false;
  bool subdivision = false;
};

struct AudioState {
  float level = 0.0f;
  bool beatDetected = false;
  bool trackPlaying = false;
  // VS1053 attenuation applied equally to left and right channels.
  uint8_t appliedAttenuation = 36;
  // Separate from the preview level so existing visuals remain unchanged.
  const MusicAnalysis* music = nullptr;
};
