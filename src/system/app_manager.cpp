#include "system/app_manager.h"
#include "apps/full_system/gh_sync.h"

#include <Arduino.h>

#include "config/audio_config.h"
#include "system/boot_sequence.h"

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
      apps_{{"Playlist + Event", &playlistEvent_, AudioConfig::playlistModeCue,
             true},
            {"Equalizer + Event", &equalizerEvent_,
             AudioConfig::equalizerModeCue, true},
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
  // The sample interface yields when DREQ is low. A missing file or a
  // stalled decoder cannot hold the startup loop waiting for a buffer.
  audio_.prepareSample(bootCue_, AudioConfig::pulseIgnitionTrack);
  if (bootCue_.file) {
    // A1 is inactive during boot. Reduce the VS1053's startup attenuation
    // by two half-dB steps per dB before the first sample reaches the codec.
    constexpr int boost = 2 * AudioConfig::pulseIgnitionBoostDb;
    static_assert(boost <= AudioConfig::startupVolumeLeft &&
                  boost <= AudioConfig::startupVolumeRight,
                  "Pulse Ignition boost exceeds startup attenuation");
    audio_.setVolume(AudioConfig::startupVolumeLeft - boost,
                     AudioConfig::startupVolumeRight - boost);
  }
  transitionStartedMs_ = millis();
  audio_.playSample(bootCue_);
  // Capture an immediate start here, before serial setup and the first loop.
  bootPhase_ = audio_.isPlaying() && bootCue_.file.position() > bootCue_.offset
                   ? BootPhase::Ignition : BootPhase::Priming;
}

void AppManager::updateBoot(uint32_t nowMs) {
  using namespace BootSequence;
  if (bootPhase_ == BootPhase::Priming) {
    // The first advance past the ID3 offset means data reached the VS1053.
    // Its playback counter only resolves whole seconds.
    if (!audio_.isPlaying() || bootCue_.file.position() <= bootCue_.offset) {
      if (audio_.isPlaying() && nowMs - transitionStartedMs_ < startTimeoutMs) return;
      audio_.stop();
      Serial.println(F("Pulse Ignition: 9009.mp3 unavailable, continuing visuals only"));
    }
    transitionStartedMs_ = nowMs;
    bootPhase_ = BootPhase::Ignition;
  }

  const uint32_t elapsed = nowMs - transitionStartedMs_;
  if (bootPhase_ == BootPhase::Ignition) {
    const int32_t visualMs = static_cast<int32_t>(elapsed) - playbackOffsetMs;
    if (visualMs < 0) return;
    if (static_cast<uint32_t>(visualMs) < animationMs) {
      drawFrame(panel_, visualMs);
      panel_.showIfDirty();
      return;
    }
    panel_.clear();
    panel_.showIfDirty();
    bootPhase_ = BootPhase::Tail;
  }
  if (bootPhase_ == BootPhase::Tail) {
    if (elapsed < animationMs) return;
    if (audio_.isPlaying()) {
      if (elapsed < animationMs + tailToleranceMs) return;
      Serial.println(F("Pulse Ignition: 9009.mp3 playback timeout"));
      audio_.stop();
    }
    finishBootCue();
    // Start the full silent interval only after black is latched and the
    // boot player has finished. No entry cue is played on this path.
    transitionStartedMs_ = millis();
    bootPhase_ = BootPhase::Dark;
    return;
  }

  if (elapsed < darkMs) return;
  bootBrightness_ = FastLED.getBrightness();
  panel_.setBrightness(0);
  bootPhase_ = BootPhase::Fade;
  transitionStartedMs_ = nowMs;
  Serial.print(F("Starting app 1/5: "));
  Serial.println(apps_[activeIndex_].name);
  apps_[activeIndex_].app->begin(context_);
}

void AppManager::finishBootCue() {
  if (!bootCue_.file) return;
  bootCue_.file.close();
  audio_.setVolume(AudioConfig::startupVolumeLeft, AudioConfig::startupVolumeRight);
}

void AppManager::finishBootFade() {
  if (bootPhase_ != BootPhase::Fade) return;
  panel_.setBrightness(bootBrightness_);
  bootPhase_ = BootPhase::Done;
}

void AppManager::update(uint32_t nowMs) {
  context_.nowMs = nowMs;
  buttons_.update(nowMs);
  updateButtonLeds();
  controls_.update();
  if (ghSync.recording()) ghSync.audioService();
  audio_.update();
  audioState_.trackPlaying = audio_.isPlaying();

  if (booting()) {
    updateBoot(nowMs);
    return;
  }
  if (bootPhase_ == BootPhase::Fade) {
    // Scale the saved brightness, never the app's pixels or audio levels.
    // App updates and controls continue on their normal path below.
    const uint32_t elapsed = nowMs - transitionStartedMs_;
    if (elapsed >= BootSequence::appFadeMs) {
      finishBootFade();
    } else {
      panel_.setBrightness(bootBrightness_ * elapsed / BootSequence::appFadeMs);
    }
  }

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
  if (!booting() && !transitionPlaying_) apps_[activeIndex_].app->stop(context_);
  audio_.stop();
  finishBootCue();
  finishBootFade();
  bootPhase_ = BootPhase::Done;
  transitionPlaying_ = false;
  clearOutputs();
}

void AppManager::handleGhSync(GhSyncCommand command) {
  const bool inGame = !booting() && !transitionPlaying_ &&
                      apps_[activeIndex_].app == &guitarHero_;
  context_.nowMs = millis();
  guitarHero_.handleGhSync(context_, command, inGame);
}

void AppManager::setGuitarHeroDevelopmentMode(bool enabled) {
  guitarHero_.setDevelopmentMode(enabled);
}

bool AppManager::untestedPlaylistActive() const {
  return !booting() && !transitionPlaying_ &&
         apps_[activeIndex_].app == &playlistEvent_ && playlistEvent_.untestedActive();
}

void AppManager::selectPlaylistVisual(uint8_t number) {
  if (untestedPlaylistActive()) playlistEvent_.selectUntested(context_, number);
}

void AppManager::togglePlaylistVisualSet() {
  if (booting() || transitionPlaying_ || apps_[activeIndex_].app != &playlistEvent_) {
    Serial.println(F("Press u while Playlist (App 1) is active."));
    return;
  }
  playlistEvent_.toggleVisualSet(context_);
}

void AppManager::handleA0DiagnosticsCommand(A0DiagnosticsCommand command) {
  if (transitionPlaying_ || apps_[activeIndex_].app != &equalizerEvent_) {
    Serial.println(F("A0 diagnostics require Equalizer mode (App 2)."));
    return;
  }
  equalizerEvent_.handleA0DiagnosticsCommand(command);
}

bool AppManager::diagnosticVolumeOverrideActive() const {
  return !transitionPlaying_ && apps_[activeIndex_].app == &equalizerEvent_ &&
         equalizerEvent_.diagnosticVolumeOverrideActive();
}

bool AppManager::waitingForMusicStart() const {
  const App* next = apps_[pendingIndex_].app;
  return booting() || (transitionPlaying_ &&
                      (next == &playlistEvent_ || next == &equalizerEvent_));
}

void AppManager::updateButtonLeds() {
  // Simon owns the physical button LEDs for its state-specific feedback.
  if (activeIndex_ == 4) return;
  if (activeIndex_ == 3) {
    guitarHero_.updateButtonLeds(context_);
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
  finishBootFade();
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
