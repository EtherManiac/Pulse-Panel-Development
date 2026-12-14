#pragma once
#include <stdint.h>
struct AudioState {
  float level = 0.0f;
  bool beatDetected = false;
  bool trackPlaying = false;
  // VS1053 attenuation applied equally to left and right channels.
  uint8_t appliedAttenuation = 36;
};
