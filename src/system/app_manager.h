#pragma once

#include "apps/runtime_apps.h"
#include "runtime/app_context.h"
#include "runtime/serial_stop_monitor.h"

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
  void setGuitarHeroDevelopmentMode(bool enabled);
  void togglePlaylistVisualSet();
  bool untestedPlaylistActive() const;
  void selectPlaylistVisual(uint8_t number);
  void handleGhSync(GhSyncCommand command);
  void handleA0DiagnosticsCommand(A0DiagnosticsCommand command);
  bool diagnosticVolumeOverrideActive() const;
  bool waitingForMusicStart() const;

 private:
  static constexpr uint8_t appCount = 5;
  // A transition cue should be short. Prevent a missing or stuck cue from
  // trapping the manager between applications indefinitely.
  static constexpr uint32_t transitionTimeoutMs = 5000;

  void updateButtonLeds();
  enum class BootPhase : uint8_t { Priming, Ignition, Tail, Dark, Fade, Done };
  bool booting() const { return bootPhase_ < BootPhase::Fade; }
  void updateBoot(uint32_t nowMs);
  void finishBootCue();
  void finishBootFade();
  void startTransition(uint32_t nowMs, uint8_t targetIndex);
  void activatePending(uint32_t nowMs);
  void clearOutputs();
  bool updateHeldExit(uint32_t nowMs, uint8_t targetIndex);

  static constexpr uint32_t guitarHeroExitHoldMs = 2000;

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
  SimonSaysApp simonSays_;
  AppDefinition apps_[appCount];
  uint8_t activeIndex_ = 0;
  uint8_t pendingIndex_ = 0;
  bool transitionPlaying_ = false;
  BootPhase bootPhase_ = BootPhase::Done;
  AudioPlayer::Sample bootCue_;
  uint8_t bootBrightness_ = 0;
  uint32_t transitionStartedMs_ = 0;
  bool guitarHeroExitHolding_ = false;
  bool guitarHeroExitTriggered_ = false;
  uint32_t guitarHeroExitStartedMs_ = 0;
};
