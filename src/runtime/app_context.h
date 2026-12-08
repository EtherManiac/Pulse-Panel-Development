#pragma once

#include "audio/audio_player.h"
#include "button_leds/button_led_bank.h"
#include "controls/button_inputs.h"
#include "controls/controls_manager.h"
#include "led/led_panel.h"
#include "types/audio_state.h"
#include "types/control_state.h"

// Shared services supplied to the currently active app. The references keep
// apps from allocating competing copies of the audio, LED, and input drivers.
struct AppContext {
  AudioPlayer& audio;
  LedPanel& panel;
  ButtonLedBank& buttonLeds;
  ButtonInputs& buttons;
  ControlsManager& controls;
  AudioState& audioState;
  ControlState& controlState;
  uint32_t nowMs = 0;
};
