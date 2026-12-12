#include "apps/runtime_apps.h"

#include <Arduino.h>

#include "config/audio_config.h"
#include "config/led_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"

namespace {
constexpr CRGB buttonColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

void stopCommon(AppContext& context) {
  context.audio.stop();
  // AppManager owns clearing the panel during a completed stop or immediately
  // before the next app begins. Keeping the last frame here prevents a stalled
  // transition cue from leaving the device looking completely dead.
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
  overlayEvents_.begin(context.panel, visualContext);
  overlaySelector_.reset();
}

void EqualizerEventApp::update(AppContext& context) {
  updateMusicControls(context, tracks_);
  tracks_.update();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.update(context.panel, visualContext);
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    if (overlayEvents_.ready(context.nowMs)) {
      const OverlayEventPatternId id = overlaySelector_.chooseNext();
      if (overlayEvents_.trigger(context.panel, visualContext, id)) {
        Serial.print(F("Equalizer overlay started: "));
        Serial.println(overlayEventPatternName(id));
      }
    } else {
      Serial.println(F("Equalizer overlay trigger ignored during dead time"));
    }
  }
  context.panel.beginEventFrame();
  if (overlayEvents_.update(context.panel, visualContext)) {
    Serial.print(F("Equalizer overlay complete: "));
    Serial.println(overlayEventPatternName(overlayEvents_.activeId()));
  }
  context.panel.showComposed();
}

void EqualizerEventApp::stop(AppContext& context) {
  overlayEvents_.cancel();
  stopCommon(context);
}

void PlaylistEventApp::resetVisualSelection() {
  for (uint8_t index = 0; index < playlistVisualCount; ++index) {
    visualPickWeights_[index] = 1;
  }
  visualPatternIndex_ = playlistVisualCount;
}

uint8_t PlaylistEventApp::chooseNextVisualPattern() {
  uint16_t totalWeight = 0;
  for (uint8_t index = 0; index < playlistVisualCount; ++index) {
    if (index != visualPatternIndex_) totalWeight += visualPickWeights_[index];
  }

  if (totalWeight == 0) return 0;

  uint16_t roll = static_cast<uint16_t>(random(totalWeight));
  uint8_t selected = 0;
  for (uint8_t index = 0; index < playlistVisualCount; ++index) {
    if (index == visualPatternIndex_) continue;
    const uint8_t weight = visualPickWeights_[index];
    if (roll < weight) {
      selected = index;
      break;
    }
    roll -= weight;
  }

  // The selected visual becomes least likely immediately after being shown.
  // Every visual not selected gains weight, so its chance rises each time it
  // is skipped. This favors variety without making the order deterministic.
  for (uint8_t index = 0; index < playlistVisualCount; ++index) {
    if (index == selected) {
      visualPickWeights_[index] = 1;
    } else if (visualPickWeights_[index] < maximumVisualWeight) {
      ++visualPickWeights_[index];
    }
  }
  return selected;
}

void PlaylistEventApp::beginVisualPattern(AppContext& context, uint8_t index) {
  visualPatternIndex_ = index % playlistVisualCount;
  visualPatternStartedMs_ = context.nowMs;
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  if (visualPatternIndex_ < newMusicPatternCount) {
    visuals_.setPattern(static_cast<NewMusicPatternId>(visualPatternIndex_));
    visuals_.begin(context.panel, visualContext);
    Serial.print(F("Playlist visual: "));
    Serial.println(newMusicPatternName(visuals_.id()));
  } else {
    legacyVisual_.begin(context.panel, visualContext);
    Serial.println(F("Playlist visual: Legacy Bar Mix"));
  }
}

void PlaylistEventApp::begin(AppContext& context) {
  context.panel.clear();
  resetVisualSelection();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  beginVisualPattern(context, chooseNextVisualPattern());
  tracks_.begin(context.audio, AudioConfig::trackCount);
  overlayEvents_.begin(context.panel, visualContext);
  overlaySelector_.reset();
}

void PlaylistEventApp::update(AppContext& context) {
  updateMusicControls(context, tracks_);
  tracks_.update();
  if (context.nowMs - visualPatternStartedMs_ >= patternDurationMs) {
    beginVisualPattern(context, chooseNextVisualPattern());
  }
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  if (visualPatternIndex_ < newMusicPatternCount) {
    visuals_.update(context.panel, visualContext);
  } else {
    legacyVisual_.update(context.panel, visualContext);
  }
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    if (overlayEvents_.ready(context.nowMs)) {
      const OverlayEventPatternId id = overlaySelector_.chooseNext();
      if (overlayEvents_.trigger(context.panel, visualContext, id)) {
        Serial.print(F("Playlist overlay started: "));
        Serial.println(overlayEventPatternName(id));
      }
    } else {
      Serial.println(F("Playlist overlay trigger ignored during dead time"));
    }
  }
  context.panel.beginEventFrame();
  if (overlayEvents_.update(context.panel, visualContext)) {
    Serial.print(F("Playlist overlay complete: "));
    Serial.println(overlayEventPatternName(overlayEvents_.activeId()));
  }
  context.panel.showComposed();
}

void PlaylistEventApp::stop(AppContext& context) {
  overlayEvents_.cancel();
  stopCommon(context);
}

void EventOnlyApp::begin(AppContext& context) {
  context.audio.stop();
  context.panel.clear();
  context.panel.clearBarOverlays();
  fireworks_.begin(context.panel);
  context.panel.show();
  Serial.println(F("Event Mode: Fireworks Show 9005 ready"));
}

void EventOnlyApp::update(AppContext& context) {
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    if (!fireworks_.active()) {
      const bool audioStarted =
          context.audio.play(AudioConfig::fireworksEventTrack);
      fireworks_.trigger(context.nowMs, audioStarted);
      Serial.println(audioStarted ? F("Fireworks Show 9005 started")
                                  : F("Fireworks Show started; audio unavailable"));
    } else if (fireworks_.spawnOverlay(context.nowMs)) {
      Serial.println(F("Silent overlay firework spawned"));
    } else {
      Serial.println(F("Silent overlay cap reached; trigger ignored"));
    }
  }

  const bool previousPressed =
      context.buttons.changed(ControlButton::Previous) &&
      context.buttons.pressed(ControlButton::Previous);
  const bool nextPressed = context.buttons.changed(ControlButton::Next) &&
                           context.buttons.pressed(ControlButton::Next);
  if (previousPressed || nextPressed) {
    Serial.println(F("Fireworks Show 9005 is the only active Event Mode effect"));
  }

  if (fireworks_.update(context.panel, context.nowMs,
                        context.audio.isPlaying())) {
    Serial.println(F("Fireworks Show 9005 complete"));
  }
  context.panel.showIfDirty();
}

void EventOnlyApp::stop(AppContext& context) {
  fireworks_.cancel();
  stopCommon(context);
}

void GuitarHeroApp::begin(AppContext& context) {
  context.panel.clear();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  introTrackFinished_ = false;
  stage1Started_ = false;
  audioHardwareReady_ = context.audio.play(AudioConfig::guitarHeroIntroTrack);
  if (!audioHardwareReady_) introTrackFinished_ = true;

  startupSequenceStartedMs_ = context.nowMs;
  mainPlaybackStarted_ = false;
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
        CRGB side = buttonColors[bar];
        side.nscale8_video(GuitarHeroStage1::targetSideBrightness);
        context.panel.setBarPixel(bar, GuitarHeroStage1::targetSideRows, side);
        context.panel.setBarPixel(bar, targetRowPosition, buttonColors[bar]);
        context.panel.setBarPixel(bar, GuitarHeroStage1::targetOuterRow, side);
      }
      context.panel.showIfDirty();
    }
    return;
  }

  if (!stage1Started_) {
    stage1Started_ = true;
    stage1_.begin(context.panel, context.buttons, context.nowMs);
    Serial.println(F("Guitar Hero Stage 1 chart started."));
  }
  stage1_.update(context.panel, context.buttons, context.nowMs);
}

void GuitarHeroApp::stop(AppContext& context) {
  stage1_.stop(context.panel);
  stopCommon(context);
}
