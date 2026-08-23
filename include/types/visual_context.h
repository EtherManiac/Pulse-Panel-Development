#pragma once
#include <Arduino.h>
#include "types/audio_state.h"
#include "types/control_state.h"

struct VisualContext {
  uint32_t nowMs;
  AudioState audio;
  ControlState controls;
};
