#include "system/app_manager.h"

#include <Arduino.h>

#include "config/audio_config.h"

namespace {
ButtonLed ledForButton(ControlButton button) {
  switch (button) {
    case ControlButton::Event: return ButtonLed::Event;
    case ControlButton::Previous: return ButtonLed::Previous;
    case ControlButton::PausePlay: return ButtonLed::PausePlay;
    case ControlButton::Next: return ButtonLed::Next;
    case ControlButton::Mode: return ButtonLed::Mode;
  }
  return ButtonLed::Event;
}
}  // namespace

AppManager::AppManager(AudioPlayer& audio, LedPanel& panel,
                       ButtonLedBank& buttonLeds, ButtonInputs& buttons,
                       ControlsManager& controls, AudioState& audioState,
                       ControlState& controlState)
    : audio_(audio),
      panel_(panel),
      buttonLeds_(buttonLeds),
      buttons_(buttons),
      controls_(controls),
      audioState_(audioState),
      controlState_(controlState),
      context_{audio_, panel_, buttonLeds_, buttons_, controls_, audioState_,
               controlState_, 0},
      apps_{{"Equalizer + Event", &equalizerEvent_,
             AudioConfig::equalizerModeCue, true},
            {"Playlist + Event", &playlistEvent_, AudioConfig::playlistModeCue,
             true},
            {"Event Only", &eventOnly_, AudioConfig::eventOnlyModeCue, true},
            {"Guitar Hero", &guitarHero_, AudioConfig::guitarHeroModeCue,
             false},
            // Simon uses the Mode + Event hold from Guitar Hero as its entry
            // gesture, so it does not need a separate transition cue.
            {"Simon Says", &simonSays_, nullptr, false}} {}

void AppManager::begin() {
  controls_.begin();
  buttons_.begin(audio_);
  updateButtonLeds();
  context_.nowMs = millis();
  Serial.print(F("Starting app 1/5: "));
  Serial.println(apps_[activeIndex_].name);
  apps_[activeIndex_].app->begin(context_);
  // Boot into App 1 with its first selected track paused. The user can start
  // playback with the Pause/Play button without changing the visual state.
  if (audio_.isPlaying()) audio_.togglePause();
}

void AppManager::update(uint32_t nowMs) {
  context_.nowMs = nowMs;
  buttons_.update(nowMs);
  updateButtonLeds();
  controls_.update();
  audio_.update();
  audioState_.trackPlaying = audio_.isPlaying();

  if (transitionPlaying_) {
    const bool transitionTimedOut =
        nowMs - transitionStartedMs_ >= transitionTimeoutMs;
    if (!audio_.isPlaying() || transitionTimedOut) {
      if (transitionTimedOut) {
        Serial.println(F("Transition cue timeout; activating pending app"));
        audio_.stop();
      }
      activatePending(nowMs);
    }
    return;
  }

  if (activeIndex_ == 3 || activeIndex_ == 4) {
    const uint8_t targetIndex = activeIndex_ == 3 ? 4 : 0;
    if (updateHeldExit(nowMs, targetIndex)) return;
    // Consume the Mode + Event chord while it is being held so Guitar Hero
    // gameplay and Simon input cannot see the escape gesture as a button press.
    if (guitarHeroExitHolding_) return;
  }

  const bool guitarHeroMenuModeEnabled =
      activeIndex_ == 3 && guitarHero_.menuScreenActive();
  const bool simonAttractModeEnabled =
      activeIndex_ == 4 && simonSays_.attractScreenActive();
  if ((apps_[activeIndex_].modeEnabled || guitarHeroMenuModeEnabled ||
       simonAttractModeEnabled) &&
      buttons_.changed(ControlButton::Mode) &&
      buttons_.pressed(ControlButton::Mode)) {
    const uint8_t targetIndex = simonAttractModeEnabled
                                    ? 0
                                    : static_cast<uint8_t>(activeIndex_ + 1);
    startTransition(nowMs, targetIndex);
    return;
  }

  apps_[activeIndex_].app->update(context_);
  audioState_.trackPlaying = audio_.isPlaying();
}

void AppManager::stop() {
  apps_[activeIndex_].app->stop(context_);
  audio_.stop();
  clearOutputs();
}

void AppManager::setGuitarHeroDevelopmentMode(bool enabled) {
  guitarHero_.setDevelopmentMode(enabled);
}

void AppManager::handleA0DiagnosticsCommand(A0DiagnosticsCommand command) {
  if (activeIndex_ != 0) {
    Serial.println(F("A0 diagnostics are available only while App 1 is active."));
    return;
  }
  equalizerEvent_.handleA0DiagnosticsCommand(command);
}

bool AppManager::diagnosticVolumeOverrideActive() const {
  return activeIndex_ == 0 && equalizerEvent_.diagnosticVolumeOverrideActive();
}

bool AppManager::app1AudioAcquisitionActive() const {
  return activeIndex_ == 0 && equalizerEvent_.audioAcquisitionActive();
}

bool AppManager::app1VolumeSliderReading(uint16_t& reading) const {
  return activeIndex_ == 0 && equalizerEvent_.volumeSliderReading(reading);
}

bool AppManager::app1VoltageMonitorReading(uint16_t& reading) const {
  return activeIndex_ == 0 && equalizerEvent_.voltageMonitorReading(reading);
}

void AppManager::updateButtonLeds() {
  // Simon owns the physical button LEDs for its state-specific feedback.
  if (activeIndex_ == 4) return;
  if (activeIndex_ == 3) {
    guitarHero_.updateButtonLeds(context_);
    return;
  }
  if (buttonLeds_.suppressed()) {
    buttonLeds_.clear();
    return;
  }
  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    const ControlButton button = static_cast<ControlButton>(index);
    buttonLeds_.set(ledForButton(button), !buttons_.pressed(button));
  }
}

bool AppManager::updateHeldExit(uint32_t nowMs, uint8_t targetIndex) {
  const bool comboPressed =
      buttons_.pressed(ControlButton::Mode) &&
      buttons_.pressed(ControlButton::Event);

  if (!comboPressed) {
    guitarHeroExitHolding_ = false;
    guitarHeroExitTriggered_ = false;
    return false;
  }

  if (!guitarHeroExitHolding_) {
    guitarHeroExitHolding_ = true;
    guitarHeroExitTriggered_ = false;
    guitarHeroExitStartedMs_ = nowMs;
    return false;
  }

  if (!guitarHeroExitTriggered_ &&
      nowMs - guitarHeroExitStartedMs_ >= guitarHeroExitHoldMs) {
    guitarHeroExitTriggered_ = true;
    startTransition(nowMs, targetIndex);
    return true;
  }

  return guitarHeroExitTriggered_;
}

void AppManager::startTransition(uint32_t nowMs, uint8_t targetIndex) {
  if (targetIndex >= appCount || targetIndex == activeIndex_) return;
  pendingIndex_ = targetIndex;
  apps_[activeIndex_].app->stop(context_);
  audio_.stop();

  Serial.print(F("Switching to app "));
  Serial.print(pendingIndex_ + 1);
  Serial.print(F("/5: "));
  Serial.println(apps_[pendingIndex_].name);

  const char* cue = apps_[pendingIndex_].transitionSound;
  transitionPlaying_ = cue != nullptr && audio_.play(cue);
  transitionStartedMs_ = nowMs;
  if (!transitionPlaying_) activatePending(nowMs);
}

void AppManager::activatePending(uint32_t nowMs) {
  clearOutputs();
  activeIndex_ = pendingIndex_;
  transitionPlaying_ = false;
  guitarHeroExitHolding_ = false;
  guitarHeroExitTriggered_ = false;
  context_.nowMs = nowMs;
  apps_[activeIndex_].app->begin(context_);
}

void AppManager::clearOutputs() {
  panel_.beginEventFrame();
  panel_.clear();
  panel_.clearBarOverlays();
  panel_.show();
  buttonLeds_.clear();
}
