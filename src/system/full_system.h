#pragma once
#include "audio/audio_player.h"
#include "audio/shuffled_track_player.h"
#include "button_leds/button_led_bank.h"
#include "controls/button_inputs.h"
#include "controls/controls_manager.h"
#include "led/led_panel.h"
#include "playlists/playlist_player.h"

class FullSystem {
 public:
  void begin();
  void update();
  void stop();
 private:
  LedPanel panel_;
  AudioPlayer audio_;
  ShuffledTrackPlayer shuffledTracks_;
  ButtonLedBank buttonLeds_;
  ButtonInputs buttons_;
  ControlsManager controls_;
  PlaylistPlayer visuals_;
  AudioState audioState_;
};
