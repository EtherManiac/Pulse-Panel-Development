#include "apps/runtime_apps.h"

#include <Arduino.h>

#include "config/audio_config.h"
#include "config/led_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"
#include "playlists/legacy_demo_playlist.h"

namespace {
constexpr ControlButton gameplayButtons[] = {
    ControlButton::Event,
    ControlButton::Previous,
    ControlButton::PausePlay,
    ControlButton::Next,
    ControlButton::Mode,
};

constexpr CRGB buttonColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

void updateEventOverlay(AppContext& context) {
  if (!context.buttons.changed(ControlButton::Event)) return;
  context.panel.setBarOverlay(0, context.buttons.pressed(ControlButton::Event),
                              CRGB::White);
}

void stopCommon(AppContext& context) {
  context.audio.stop();
  context.panel.clear();
  context.panel.clearBarOverlays();
  context.panel.show();
  context.buttonLeds.clear();
}

void updateMusicControls(AppContext& context, ShuffledTrackPlayer& tracks) {
  if (context.buttons.changed(ControlButton::Previous) &&
      context.buttons.pressed(ControlButton::Previous)) {
    tracks.previous();
  }
  if (context.buttons.changed(ControlButton::PausePlay) &&
      context.buttons.pressed(ControlButton::PausePlay)) {
    tracks.togglePause();
  }
  if (context.buttons.changed(ControlButton::Next) &&
      context.buttons.pressed(ControlButton::Next)) {
    tracks.next();
  }
}
}  // namespace

void EqualizerEventApp::begin(AppContext& context) {
  context.panel.clear();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.begin(audioMeterPlaylist(), context.panel, visualContext);
  tracks_.begin(context.audio, AudioConfig::trackCount);
}

void EqualizerEventApp::update(AppContext& context) {
  updateEventOverlay(context);
  updateMusicControls(context, tracks_);
  tracks_.update();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.update(context.panel, visualContext);
}

void EqualizerEventApp::stop(AppContext& context) { stopCommon(context); }

void PlaylistEventApp::begin(AppContext& context) {
  context.panel.clear();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.begin(legacyDemoPlaylist(), context.panel, visualContext);
  tracks_.begin(context.audio, AudioConfig::trackCount);
}

void PlaylistEventApp::update(AppContext& context) {
  updateEventOverlay(context);
  updateMusicControls(context, tracks_);
  tracks_.update();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.update(context.panel, visualContext);
}

void PlaylistEventApp::stop(AppContext& context) { stopCommon(context); }

void EventOnlyApp::begin(AppContext& context) {
  context.audio.stop();
  context.panel.clear();
  context.panel.clearBarOverlays();
  context.panel.show();
}

void EventOnlyApp::update(AppContext& context) {
  updateEventOverlay(context);
  context.panel.showIfDirty();
}

void EventOnlyApp::stop(AppContext& context) { stopCommon(context); }

void GuitarHeroApp::begin(AppContext& context) {
  context.panel.clear();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  audioHardwareReady_ = context.audio.play(AudioConfig::guitarHeroIntroTrack);
  if (!audioHardwareReady_) introTrackFinished_ = true;

  startupSequenceStartedMs_ = context.nowMs;
  mainPlaybackStarted_ = false;
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  pulses_.begin(context.panel, visualContext);
  context.panel.showIfDirty();
  Serial.println(F("Guitar Hero app started; all five buttons are active."));
}

void GuitarHeroApp::update(AppContext& context) {
  const uint32_t startupElapsedMs = context.nowMs - startupSequenceStartedMs_;
  const bool startupComplete =
      startupElapsedMs >= targetRowDelayMs + targetRowSequenceMs;

  if (audioHardwareReady_ && !introTrackFinished_ && !context.audio.isPlaying()) {
    introTrackFinished_ = true;
    Serial.println(F("Guitar Hero startup track complete"));
  }
  if (audioHardwareReady_ && introTrackFinished_ && startupComplete) {
    if (!mainPlaybackStarted_) {
      mainPlaybackStarted_ = context.audio.play(AudioConfig::guitarHeroMainTrack);
    } else if (!context.audio.isPlaying()) {
      context.audio.play(AudioConfig::guitarHeroMainTrack);
    }
  }

  if (!startupComplete) {
    if (startupElapsedMs >= targetRowDelayMs) {
      const uint8_t litTargets = min<uint8_t>(
          gameplayButtonCount,
          1 + (startupElapsedMs - targetRowDelayMs) / targetLightStepMs);
      for (uint8_t bar = 0; bar < litTargets; ++bar) {
        context.panel.setBarPixel(bar, targetRowPosition, buttonColors[bar]);
      }
      context.panel.showIfDirty();
    }
    return;
  }

  for (ControlButton button : gameplayButtons) {
    if (!context.buttons.changed(button)) continue;
    const bool pressed = context.buttons.pressed(button);
    const uint8_t bar = static_cast<uint8_t>(button);
    if (pressed) {
      if (!pulses_.beginHold(bar, buttonColors[bar], context.nowMs)) {
        Serial.println(F("Pulse queue full; trigger ignored"));
      }
    } else {
      pulses_.endHold(bar, context.nowMs);
    }
  }

  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  pulses_.update(context.panel, visualContext);
  for (uint8_t bar = 0; bar < gameplayButtonCount; ++bar) {
    context.panel.setBarPixel(bar, targetRowPosition, buttonColors[bar]);
  }
  context.panel.showIfDirty();
}

void GuitarHeroApp::stop(AppContext& context) { stopCommon(context); }
