#include "apps/runtime_apps.h"

#include <Arduino.h>

#include "config/audio_config.h"
#include "config/led_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"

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

void updateRandomEventOverlay(AppContext& context, EventPattern& events,
                              EventPatternSelector& selector) {
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    const EventPatternId selected = selector.chooseNext();
    events.select(selected);
    const VisualContext visualContext{context.nowMs, context.audioState,
                                      context.controlState};
    events.trigger(context.panel, visualContext);
    Serial.print(F("Overlay event started: "));
    Serial.println(eventPatternName(selected));
  }

  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  if (events.updateOverlay(context.panel, visualContext)) {
    Serial.print(F("Overlay event complete: "));
    Serial.println(eventPatternName(events.selected()));
  }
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
  events_.begin(context.panel, visualContext);
  eventSelector_.reset();
  visuals_.begin(audioMeterPlaylist(), context.panel, visualContext);
  tracks_.begin(context.audio, AudioConfig::trackCount);
}

void EqualizerEventApp::update(AppContext& context) {
  updateMusicControls(context, tracks_);
  tracks_.update();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.update(context.panel, visualContext);
  updateRandomEventOverlay(context, events_, eventSelector_);
  context.panel.showIfDirty();
}

void EqualizerEventApp::stop(AppContext& context) { stopCommon(context); }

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
  events_.begin(context.panel, visualContext);
  eventSelector_.reset();
  beginVisualPattern(context, chooseNextVisualPattern());
  tracks_.begin(context.audio, AudioConfig::trackCount);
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
  updateRandomEventOverlay(context, events_, eventSelector_);
  context.panel.showIfDirty();
}

void PlaylistEventApp::stop(AppContext& context) { stopCommon(context); }

void EventOnlyApp::begin(AppContext& context) {
  context.audio.stop();
  context.panel.clear();
  context.panel.clearBarOverlays();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  events_.begin(context.panel, visualContext);
  context.panel.show();
  Serial.println(F("Event Mode entered"));
  logSelection(F("Event selected: "));
}

void EventOnlyApp::update(AppContext& context) {
  if (context.buttons.changed(ControlButton::Previous) &&
      context.buttons.pressed(ControlButton::Previous)) {
    events_.cancel(context.panel);
    events_.selectPrevious();
    logSelection(F("Event selected: "));
  }
  if (context.buttons.changed(ControlButton::Next) &&
      context.buttons.pressed(ControlButton::Next)) {
    events_.cancel(context.panel);
    events_.selectNext();
    logSelection(F("Event selected: "));
  }
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    const VisualContext visualContext{context.nowMs, context.audioState,
                                      context.controlState};
    events_.trigger(context.panel, visualContext);
    Serial.print(F("Event started: "));
    Serial.println(eventPatternName(events_.selected()));
  }

  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  if (events_.update(context.panel, visualContext)) {
    Serial.print(F("Event complete: "));
    Serial.println(eventPatternName(events_.selected()));
  }
  context.panel.showIfDirty();
}

void EventOnlyApp::stop(AppContext& context) { stopCommon(context); }

void EventOnlyApp::logSelection(const __FlashStringHelper* prefix) const {
  Serial.print(prefix);
  Serial.println(eventPatternName(events_.selected()));
}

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
