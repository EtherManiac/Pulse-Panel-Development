#pragma once

#include "apps/runtime_apps.h"
#include "runtime/app_context.h"

struct AppDefinition {
  const char* name;
  App* app;
  const char* transitionSound;
  bool modeEnabled;
};

class AppManager {
 public:
  AppManager(AudioPlayer& audio, LedPanel& panel, ButtonLedBank& buttonLeds,
             ButtonInputs& buttons, ControlsManager& controls,
             AudioState& audioState, ControlState& controlState);

  void begin();
  void update(uint32_t nowMs);
  void stop();

 private:
  static constexpr uint8_t appCount = 4;

  void updateButtonLeds();
  void startTransition(uint32_t nowMs);
  void activatePending(uint32_t nowMs);
  void clearOutputs();

  AudioPlayer& audio_;
  LedPanel& panel_;
  ButtonLedBank& buttonLeds_;
  ButtonInputs& buttons_;
  ControlsManager& controls_;
  AudioState& audioState_;
  ControlState& controlState_;
  AppContext context_;

  EqualizerEventApp equalizerEvent_;
  PlaylistEventApp playlistEvent_;
  EventOnlyApp eventOnly_;
  GuitarHeroApp guitarHero_;
  AppDefinition apps_[appCount];
  uint8_t activeIndex_ = 0;
  uint8_t pendingIndex_ = 0;
  bool transitionPlaying_ = false;
};
