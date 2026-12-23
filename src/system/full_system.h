#pragma once
#include "audio/audio_player.h"
#include "button_leds/button_led_bank.h"
#include "controls/button_inputs.h"
#include "controls/controls_manager.h"
#include "led/led_panel.h"
#include "runtime/serial_stop_monitor.h"
#include "system/app_manager.h"

class FullSystem {
 public:
  FullSystem();
  void begin();
  void update();
  void stop();
  void setGuitarHeroDevelopmentMode(bool enabled);
  void togglePlaylistVisualSet();
  bool untestedPlaylistActive() const { return appManager_.untestedPlaylistActive(); }
  void selectPlaylistVisual(uint8_t number) { appManager_.selectPlaylistVisual(number); }
  void handleGhSync(GhSyncCommand command) { appManager_.handleGhSync(command); }
  void handleA0DiagnosticsCommand(A0DiagnosticsCommand command);
 private:
  void updateVolumeFromSlider();

  uint8_t lastSliderAttenuation_ = 0xFF;
  LedPanel panel_;
  AudioPlayer audio_;
  ButtonLedBank buttonLeds_;
  ButtonInputs buttons_;
  ControlsManager controls_;
  AudioState audioState_;
  ControlState controlState_;
  AppManager appManager_;
};
