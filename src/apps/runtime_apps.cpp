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

constexpr ControlButton guitarHeroCalibrationCode[4] = {
    ControlButton::Previous,
    ControlButton::Previous,
    ControlButton::Mode,
    ControlButton::PausePlay,
};

const __FlashStringHelper* calibrationButtonName(uint8_t index) {
  switch (static_cast<ControlButton>(index)) {
    case ControlButton::Event: return F("Event");
    case ControlButton::Previous: return F("Previous");
    case ControlButton::PausePlay: return F("PausePlay");
    case ControlButton::Next: return F("Next");
    case ControlButton::Mode: return F("Mode");
  }
  return F("Unknown");
}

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
  context.buttonLeds.setSuppressed(false);
  context.panel.clear();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  introTrackFinished_ = false;
  audioHardwareReady_ = context.audio.play(AudioConfig::guitarHeroIntroTrack);
  if (!audioHardwareReady_) introTrackFinished_ = true;

  startupSequenceStartedMs_ = context.nowMs;
  preRollStartedMs_ = 0;
  songZeroMs_ = 0;
  replayGapStartedMs_ = 0;
  audioStartFailureReported_ = false;
  songSessionState_ = SongSessionState::Waiting;
  calibrationState_ = CalibrationState::Inactive;
  calibrationCodeStep_ = 0;
  calibrationCodeDeadlineMs_ = 0;
  context.panel.showIfDirty();
  Serial.println(F("Guitar Hero app started; all five buttons are active."));
}

void GuitarHeroApp::update(AppContext& context) {
  if (calibrationState_ != CalibrationState::Inactive) {
    updateCalibration(context);
    return;
  }

  if (calibrationEntryEnabled && updateCalibrationEntryCode(context)) return;

  const uint32_t startupElapsedMs = context.nowMs - startupSequenceStartedMs_;
  const bool startupComplete =
      startupElapsedMs >= targetRowDelayMs + targetRowSequenceMs;

  if (audioHardwareReady_ && !introTrackFinished_ && !context.audio.isPlaying()) {
    introTrackFinished_ = true;
    Serial.println(F("Guitar Hero startup track complete"));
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

  // Do not start the song or chart until both the visual startup choreography
  // and the startup cue have completed. The completed target reveal remains
  // on screen while a longer startup cue finishes.
  if (!introTrackFinished_) return;

  if (songSessionState_ == SongSessionState::Waiting) {
    beginSongPreRoll(context);
    return;
  }

  if (songSessionState_ == SongSessionState::PreRoll) {
    const uint32_t preRollElapsed = context.nowMs - preRollStartedMs_;
    if (preRollElapsed >= GuitarHeroStage1::preRollMs) {
      // The playback request timestamp is the default song-zero reference.
      // The existing audio offset and the reversible system synchronization
      // trial are combined here once, inside the shared chart timeline.
      songZeroMs_ = addSignedMs(context.nowMs,
                                GuitarHeroStage1::chartOriginOffsetMs);
      stage1_.setChartZeroMs(songZeroMs_);
      const int32_t chartTime =
          signedTimeDelta(context.nowMs, songZeroMs_);
      stage1_.update(context.panel, context.buttons, context.nowMs,
                     chartTime);
      if (context.audio.play(AudioConfig::guitarHeroMainTrack)) {
        songSessionState_ = SongSessionState::Playing;
        Serial.println(F("Guitar Hero Take Me Out Easy playback started."));
        Serial.print(F("Guitar Hero timing: request_ms="));
        Serial.print(context.nowMs);
        Serial.print(F(", chart_origin_ms="));
        Serial.print(songZeroMs_);
        Serial.print(F(", audio_offset_ms="));
        Serial.print(GuitarHeroStage1::audioStartLatencyMs);
        Serial.print(F(", system_sync_offset_ms="));
        Serial.print(GuitarHeroStage1::systemSyncOffsetMs);
        Serial.print(F(", effective_chart_origin_offset_ms="));
        Serial.println(GuitarHeroStage1::chartOriginOffsetMs);
      } else {
        if (!audioStartFailureReported_) {
          Serial.println(F("Guitar Hero 0016.mp3 failed to start; retrying after gap."));
          audioStartFailureReported_ = true;
        }
        beginReplayGap(context);
      }
    } else {
      stage1_.update(
          context.panel, context.buttons, context.nowMs,
          signedTimeDelta(context.nowMs, songZeroMs_));
    }
    return;
  }

  if (songSessionState_ == SongSessionState::Playing) {
    const int32_t chartTime = signedTimeDelta(context.nowMs, songZeroMs_);
    stage1_.update(context.panel, context.buttons, context.nowMs, chartTime);
    if (!context.audio.isPlaying()) {
      if (stage1_.isComplete()) {
        Serial.println(F("Guitar Hero Take Me Out Easy playback and chart complete."));
      } else {
        Serial.println(F("Guitar Hero audio ended before chart completion."));
      }
      beginReplayGap(context);
    }
    return;
  }

  if (songSessionState_ == SongSessionState::ReplayGap) {
    stage1_.renderIdle(context.panel);
    if (context.nowMs - replayGapStartedMs_ >= replayGapMs) {
      beginSongPreRoll(context);
    }
  }
}

void GuitarHeroApp::stop(AppContext& context) {
  abortCalibrationForStop();
  stage1_.stop(context.panel);
  context.buttonLeds.setSuppressed(false);
  stopCommon(context);
}

void GuitarHeroApp::beginSongPreRoll(AppContext& context) {
  preRollStartedMs_ = context.nowMs;
  songZeroMs_ = addSignedMs(
      context.nowMs + GuitarHeroStage1::preRollMs,
      GuitarHeroStage1::chartOriginOffsetMs);
  audioStartFailureReported_ = false;
  songSessionState_ = SongSessionState::PreRoll;
  stage1_.begin(context.panel, context.buttons, context.nowMs, songZeroMs_);
  Serial.println(F("Guitar Hero Take Me Out Easy visual pre-roll started."));
}

void GuitarHeroApp::beginReplayGap(AppContext& context) {
  context.audio.stop();
  stage1_.stop(context.panel);
  replayGapStartedMs_ = context.nowMs;
  songSessionState_ = SongSessionState::ReplayGap;
}

uint32_t GuitarHeroApp::addSignedMs(uint32_t timestamp, int16_t offset) {
  return timestamp + static_cast<int32_t>(offset);
}

int32_t GuitarHeroApp::signedTimeDelta(uint32_t timestamp,
                                       uint32_t reference) {
  return static_cast<int32_t>(timestamp - reference);
}

int8_t GuitarHeroApp::freshButton(const AppContext& context) {
  int8_t result = -1;
  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    const ControlButton button = static_cast<ControlButton>(index);
    if (!context.buttons.changed(button) || !context.buttons.pressed(button)) {
      continue;
    }
    if (result >= 0) return -2;
    result = static_cast<int8_t>(index);
  }
  return result;
}

bool GuitarHeroApp::updateCalibrationEntryCode(AppContext& context) {
  if (calibrationCodeStep_ != 0 &&
      static_cast<int32_t>(context.nowMs - calibrationCodeDeadlineMs_) >= 0) {
    calibrationCodeStep_ = 0;
    calibrationCodeDeadlineMs_ = 0;
  }

  const int8_t pressed = freshButton(context);
  if (pressed < 0) return false;
  const ControlButton button = static_cast<ControlButton>(pressed);

  if (calibrationCodeStep_ == 0) {
    if (button != guitarHeroCalibrationCode[0]) return false;
    calibrationCodeStep_ = 1;
    calibrationCodeDeadlineMs_ = context.nowMs + calibrationCodeWindowMs;
    return false;
  }

  if (button != guitarHeroCalibrationCode[calibrationCodeStep_]) {
    calibrationCodeStep_ = 0;
    calibrationCodeDeadlineMs_ = 0;
    return false;
  }

  ++calibrationCodeStep_;
  calibrationCodeDeadlineMs_ = context.nowMs + calibrationCodeWindowMs;
  if (calibrationCodeStep_ < 4) return false;

  calibrationCodeStep_ = 0;
  calibrationCodeDeadlineMs_ = 0;
  enterCalibration(context);
  return true;
}

void GuitarHeroApp::enterCalibration(AppContext& context) {
  context.audio.stop();
  stage1_.stop(context.panel);
  context.panel.clear();
  context.panel.showIfDirty();
  context.buttonLeds.setSuppressed(true);
  context.buttonLeds.clear();

  calibrationState_ = CalibrationState::WaitRelease;
  calibrationStatus_ = CalibrationStatus::Complete;
  calibrationPressCount_ = 0;
  calibrationDroppedCount_ = 0;
  calibrationRequestUs_ = 0;
  calibrationRequestMs_ = 0;
  calibrationAcceptedUs_ = 0;
  calibrationFirstFeedUs_ = 0;
  calibrationPlaybackEndUs_ = 0;
  calibrationUncorrectedOriginUs_ = 0;
  calibrationNormalOriginUs_ = 0;
  calibrationLastPollUs_ = micros();
  calibrationMaxPollGapUs_ = 0;
  calibrationExportPressIndex_ = 0;
  calibrationExportBeatIndex_ = 0;
  Serial.println(F("Guitar Hero calibration armed; release all buttons."));
}

void GuitarHeroApp::updateCalibration(AppContext& context) {
  context.buttonLeds.clear();

  switch (calibrationState_) {
    case CalibrationState::WaitRelease:
      for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
        if (context.buttons.pressed(static_cast<ControlButton>(index))) return;
      }
      startCalibrationPlayback(context);
      return;

    case CalibrationState::Playing: {
      captureCalibrationPresses(context);
      const uint32_t nowUs = micros();
      const uint32_t elapsedUs = signedUsDelta(nowUs, calibrationAcceptedUs_);
      if (!context.audio.isPlaying()) {
        calibrationPlaybackEndUs_ = nowUs;
        calibrationStatus_ =
            elapsedUs >= static_cast<int32_t>(calibrationExpectedDurationMs * 1000UL -
                                               2000000UL)
                ? CalibrationStatus::Complete
                : CalibrationStatus::PlaybackFailed;
        beginCalibrationExport(context, calibrationStatus_);
      } else if (elapsedUs >=
                 static_cast<int32_t>(calibrationPlaybackTimeoutMs * 1000UL)) {
        context.audio.stop();
        calibrationPlaybackEndUs_ = nowUs;
        beginCalibrationExport(context, CalibrationStatus::Timeout);
      }
      return;
    }

    case CalibrationState::ExportMetadata:
      exportCalibrationMetadata();
      calibrationState_ = CalibrationState::ExportPressHeader;
      return;

    case CalibrationState::ExportPressHeader:
      exportCalibrationPressHeader();
      calibrationExportPressIndex_ = 0;
      calibrationState_ = CalibrationState::ExportPressRows;
      return;

    case CalibrationState::ExportPressRows:
      if (calibrationExportPressIndex_ < calibrationPressCount_) {
        exportCalibrationPressRow(calibrationExportPressIndex_++);
      } else {
        calibrationState_ = CalibrationState::ExportBeatHeader;
      }
      return;

    case CalibrationState::ExportBeatHeader:
      exportCalibrationBeatHeader();
      calibrationExportBeatIndex_ = 0;
      calibrationState_ = CalibrationState::ExportBeatRows;
      return;

    case CalibrationState::ExportBeatRows:
      if (calibrationExportBeatIndex_ < calibrationExpectedClickCount) {
        exportCalibrationBeatRow(calibrationExportBeatIndex_++);
      } else {
        finishCalibrationExport(context);
      }
      return;

    case CalibrationState::Inactive:
      return;
  }
}

void GuitarHeroApp::startCalibrationPlayback(AppContext& context) {
  calibrationSessionId_++;
  if (calibrationSessionId_ == 0) calibrationSessionId_ = 1;
  calibrationPressCount_ = 0;
  calibrationDroppedCount_ = 0;
  calibrationFirstFeedUs_ = 0;
  calibrationPlaybackEndUs_ = 0;
  calibrationUncorrectedOriginUs_ = 0;
  calibrationMaxPollGapUs_ = 0;

  char filename[13];
  snprintf(filename, sizeof(filename), "%04u.mp3",
           static_cast<unsigned>(AudioConfig::guitarHeroCalibrationTrackId));
  calibrationRequestUs_ = micros();
  calibrationRequestMs_ = millis();
  const bool accepted = context.audio.play(filename);
  calibrationAcceptedUs_ = micros();
  calibrationUncorrectedOriginUs_ = calibrationAcceptedUs_;
  calibrationNormalOriginUs_ = addSignedUs(
      calibrationAcceptedUs_,
      static_cast<int32_t>(GuitarHeroStage1::audioStartLatencyMs) * 1000L);

  if (!accepted) {
    calibrationStatus_ = CalibrationStatus::StartFailed;
    calibrationPlaybackEndUs_ = calibrationAcceptedUs_;
    beginCalibrationExport(context, calibrationStatus_);
    return;
  }

  calibrationLastPollUs_ = calibrationAcceptedUs_;
  calibrationState_ = CalibrationState::Playing;
}

void GuitarHeroApp::captureCalibrationPresses(AppContext& context) {
  const uint32_t nowUs = micros();
  const uint32_t pollGapUs = nowUs - calibrationLastPollUs_;
  if (pollGapUs > calibrationMaxPollGapUs_) {
    calibrationMaxPollGapUs_ = pollGapUs;
  }
  calibrationLastPollUs_ = nowUs;

  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    const ControlButton button = static_cast<ControlButton>(index);
    if (!context.buttons.changed(button) || !context.buttons.pressed(button)) {
      continue;
    }

    if (calibrationPressCount_ >= calibrationMaxPresses) {
      ++calibrationDroppedCount_;
      continue;
    }

    CalibrationPress& record = calibrationPresses_[calibrationPressCount_++];
    record.rawElapsedUs = signedUsDelta(
        context.buttons.changedAtMicros(button), calibrationRequestUs_);
    record.debouncedElapsedUs = signedUsDelta(
        context.buttons.debouncedAtMicros(button), calibrationRequestUs_);
    const int32_t judgeElapsedMs = signedTimeDelta(
        context.buttons.changedAt(button), calibrationRequestMs_);
    record.judgeElapsedUs = judgeElapsedMs * 1000L;
    record.buttonIndex = index;
    record.rawAvailable = true;
  }
}

void GuitarHeroApp::beginCalibrationExport(AppContext& context,
                                            CalibrationStatus status) {
  (void)context;
  calibrationStatus_ = status;
  prepareCalibrationMatches();
  calibrationExportPressIndex_ = 0;
  calibrationExportBeatIndex_ = 0;
  calibrationState_ = CalibrationState::ExportMetadata;
}

void GuitarHeroApp::prepareCalibrationMatches() {
  for (uint8_t click = 0; click < calibrationExpectedClickCount; ++click) {
    calibrationMatchedPress_[click] = -1;
  }

  const int32_t normalOffsetUs = signedUsDelta(
      calibrationUncorrectedOriginUs_, calibrationRequestUs_);
  for (uint16_t pressIndex = 0; pressIndex < calibrationPressCount_;
       ++pressIndex) {
    const int32_t elapsedUs =
        calibrationPresses_[pressIndex].judgeElapsedUs - normalOffsetUs;
    if (elapsedUs < static_cast<int32_t>(calibrationFirstClickMs * 1000UL +
                                         calibrationCountInClickCount *
                                             calibrationClickIntervalMs * 1000UL) ||
        elapsedUs > static_cast<int32_t>((calibrationFirstClickMs +
                                          107UL * calibrationClickIntervalMs) *
                                         1000UL)) {
      continue;
    }

    int8_t nearest = -1;
    int32_t nearestError = 0;
    for (uint8_t click = calibrationCountInClickCount;
         click < calibrationExpectedClickCount; ++click) {
      const int32_t expectedUs = static_cast<int32_t>(
          (calibrationFirstClickMs +
           static_cast<uint32_t>(click) * calibrationClickIntervalMs) *
          1000UL);
      const int32_t error = elapsedUs - expectedUs;
      const int32_t absoluteError = error < 0 ? -error : error;
      if (nearest < 0 || absoluteError < (nearestError < 0 ? -nearestError
                                                           : nearestError)) {
        nearest = static_cast<int8_t>(click);
        nearestError = error;
      }
    }

    if (nearest >= 0 &&
        (nearestError < 0 ? -nearestError : nearestError) <=
            static_cast<int32_t>(calibrationMatchRadiusMs * 1000UL)) {
      int16_t& selected = calibrationMatchedPress_[nearest];
      if (selected < 0) {
        selected = static_cast<int16_t>(pressIndex);
      } else {
        const int32_t selectedElapsed =
            calibrationPresses_[selected].judgeElapsedUs - normalOffsetUs;
        const int32_t selectedExpectedUs = static_cast<int32_t>(
            (calibrationFirstClickMs +
             static_cast<uint32_t>(nearest) * calibrationClickIntervalMs) *
            1000UL);
        const int32_t selectedError = selectedElapsed - selectedExpectedUs;
        const int32_t selectedAbsolute =
            selectedError < 0 ? -selectedError : selectedError;
        const int32_t currentAbsolute =
            nearestError < 0 ? -nearestError : nearestError;
        if (currentAbsolute < selectedAbsolute) {
          selected = static_cast<int16_t>(pressIndex);
        }
      }
    }
  }
}

void GuitarHeroApp::exportCalibrationMetadata() {
  Serial.print(F("CAL_SESSION_BEGIN,"));
  Serial.println(calibrationSessionId_);
  Serial.println(F("session_id,schema_version,status,track_id,expected_click_count,countin_click_count,expected_duration_ms,clock_reference,request_us,accepted_us,first_feed_us,playback_end_us,normal_timeline_origin_us,existing_audio_offset_ms,existing_input_offset_ms,chart_scale,clock_resolution_us,press_count,dropped_count,max_poll_gap_us"));
  Serial.print(calibrationSessionId_);
  Serial.print(F(",1,"));
  Serial.print(calibrationStatusName(calibrationStatus_));
  Serial.print(F(","));
  Serial.print(AudioConfig::guitarHeroCalibrationTrackId);
  Serial.print(F(",108,8,67000,micros_since_boot_press_elapsed_from_request,"));
  Serial.print(calibrationRequestUs_);
  Serial.print(F(","));
  Serial.print(calibrationAcceptedUs_);
  Serial.print(F(",,"));
  if (calibrationPlaybackEndUs_ != 0) Serial.print(calibrationPlaybackEndUs_);
  Serial.print(F(","));
  Serial.print(calibrationNormalOriginUs_);
  Serial.print(F(","));
  Serial.print(GuitarHeroStage1::audioStartLatencyMs);
  Serial.print(F(","));
  Serial.print(GuitarHeroStage1::inputCalibrationMs);
  Serial.print(F(",1.000000,"));
  Serial.print(calibrationClockResolutionUs);
  Serial.print(F(","));
  Serial.print(calibrationPressCount_);
  Serial.print(F(","));
  Serial.print(calibrationDroppedCount_);
  Serial.print(F(","));
  Serial.println(calibrationMaxPollGapUs_);
  Serial.print(F("CAL_INFO,uncorrected_timeline_origin_us,"));
  Serial.println(calibrationUncorrectedOriginUs_);
  Serial.println(F("# elapsed_from_normal_origin_us and provisional_error_us use the uncorrected playback request reference; corrected App 4 origin is reported in normal_timeline_origin_us"));
  Serial.println(F("# first_feed_us is unavailable from the current audio API"));
}

void GuitarHeroApp::exportCalibrationPressHeader() {
  Serial.println(F("session_id,press_index,button_index,button_name,raw_edge_us,debounced_edge_us,judge_edge_us,raw_available,elapsed_from_request_us,elapsed_from_normal_origin_us,nearest_click_index,expected_click_ms,provisional_error_us,region,match_status"));
}

void GuitarHeroApp::exportCalibrationPressRow(uint16_t index) {
  const CalibrationPress& press = calibrationPresses_[index];
  const int32_t normalOffsetUs = signedUsDelta(
      calibrationUncorrectedOriginUs_, calibrationRequestUs_);
  const int32_t elapsedNormalUs = press.judgeElapsedUs - normalOffsetUs;

  int8_t nearest = 0;
  int32_t nearestError = elapsedNormalUs -
      static_cast<int32_t>(calibrationFirstClickMs * 1000UL);
  for (uint8_t click = 1; click < calibrationExpectedClickCount; ++click) {
    const int32_t expectedUs = static_cast<int32_t>(
        (calibrationFirstClickMs +
         static_cast<uint32_t>(click) * calibrationClickIntervalMs) * 1000UL);
    const int32_t error = elapsedNormalUs - expectedUs;
    const int32_t absoluteError = error < 0 ? -error : error;
    const int32_t nearestAbsolute =
        nearestError < 0 ? -nearestError : nearestError;
    if (absoluteError < nearestAbsolute) {
      nearest = static_cast<int8_t>(click);
      nearestError = error;
    }
  }

  const bool inMeasurement = elapsedNormalUs >=
                                 static_cast<int32_t>((calibrationFirstClickMs +
                                                       calibrationCountInClickCount *
                                                           calibrationClickIntervalMs) *
                                                      1000UL) &&
                             elapsedNormalUs <= static_cast<int32_t>(
                                 (calibrationFirstClickMs + 107UL *
                                  calibrationClickIntervalMs) * 1000UL);
  const bool withinRadius = inMeasurement &&
      (nearestError < 0 ? -nearestError : nearestError) <=
          static_cast<int32_t>(calibrationMatchRadiusMs * 1000UL);
  const bool matched = withinRadius &&
      calibrationMatchedPress_[nearest] == static_cast<int16_t>(index);

  Serial.print(calibrationSessionId_);
  Serial.print(F(","));
  Serial.print(index);
  Serial.print(F(","));
  Serial.print(press.buttonIndex);
  Serial.print(F(","));
  Serial.print(calibrationButtonName(press.buttonIndex));
  Serial.print(F(","));
  if (press.rawAvailable) {
    Serial.print(addSignedUs(calibrationRequestUs_, press.rawElapsedUs));
  }
  Serial.print(F(","));
  Serial.print(addSignedUs(calibrationRequestUs_, press.debouncedElapsedUs));
  Serial.print(F(","));
  Serial.print(addSignedUs(calibrationRequestUs_, press.judgeElapsedUs));
  Serial.print(F(","));
  Serial.print(press.rawAvailable ? 1 : 0);
  Serial.print(F(","));
  Serial.print(press.judgeElapsedUs);
  Serial.print(F(","));
  Serial.print(elapsedNormalUs);
  Serial.print(F(","));
  Serial.print(nearest);
  Serial.print(F(","));
  Serial.print(calibrationFirstClickMs +
               static_cast<uint32_t>(nearest) * calibrationClickIntervalMs);
  Serial.print(F(","));
  Serial.print(nearestError);
  Serial.print(F(","));
  if (elapsedNormalUs < static_cast<int32_t>(calibrationFirstClickMs * 1000UL)) {
    Serial.print(F("before_first"));
    Serial.print(F(",unmatched"));
  } else if (elapsedNormalUs < static_cast<int32_t>(
                 (calibrationFirstClickMs + calibrationCountInClickCount *
                  calibrationClickIntervalMs) * 1000UL)) {
    Serial.print(F("count-in,count-in"));
  } else if (elapsedNormalUs <= static_cast<int32_t>(
                 (calibrationFirstClickMs + 107UL * calibrationClickIntervalMs) *
                 1000UL)) {
    Serial.print(F("measurement,"));
    if (!withinRadius) {
      Serial.print(F("unmatched"));
    } else if (matched) {
      Serial.print(F("matched"));
    } else {
      Serial.print(F("duplicate"));
    }
  } else {
    Serial.print(F("trailing,unmatched"));
  }
  Serial.println();
}

void GuitarHeroApp::exportCalibrationBeatHeader() {
  Serial.println(F("session_id,click_index,expected_click_ms,phase,matched_press_index,provisional_error_us,match_status"));
}

void GuitarHeroApp::exportCalibrationBeatRow(uint8_t clickIndex) {
  Serial.print(calibrationSessionId_);
  Serial.print(F(","));
  Serial.print(clickIndex);
  Serial.print(F(","));
  Serial.print(calibrationFirstClickMs +
               static_cast<uint32_t>(clickIndex) * calibrationClickIntervalMs);
  Serial.print(F(","));
  Serial.print(clickIndex < calibrationCountInClickCount ? F("count-in")
                                                        : F("measurement"));
  Serial.print(F(","));
  const int16_t matched = calibrationMatchedPress_[clickIndex];
  if (matched < 0) {
    Serial.println(F(",,missing"));
    return;
  }
  const int32_t normalOffsetUs = signedUsDelta(
      calibrationUncorrectedOriginUs_, calibrationRequestUs_);
  const int32_t expectedUs = static_cast<int32_t>(
      (calibrationFirstClickMs +
       static_cast<uint32_t>(clickIndex) * calibrationClickIntervalMs) * 1000UL);
  const int32_t error = calibrationPresses_[matched].judgeElapsedUs -
                        normalOffsetUs - expectedUs;
  Serial.print(matched);
  Serial.print(F(","));
  Serial.print(error);
  Serial.println(F(",matched"));
}

void GuitarHeroApp::finishCalibrationExport(AppContext& context) {
  Serial.print(F("CAL_SESSION_END,"));
  Serial.println(calibrationSessionId_);
  context.buttonLeds.setSuppressed(false);
  begin(context);
}

void GuitarHeroApp::abortCalibrationForStop() {
  if (calibrationState_ == CalibrationState::Inactive) return;
  Serial.print(F("CAL_SESSION_ABORTED,"));
  Serial.print(calibrationSessionId_);
  Serial.print(F(","));
  Serial.println(calibrationStatusName(CalibrationStatus::Aborted));
  calibrationState_ = CalibrationState::Inactive;
}

const __FlashStringHelper* GuitarHeroApp::calibrationStatusName(
    CalibrationStatus status) {
  switch (status) {
    case CalibrationStatus::Complete: return F("complete");
    case CalibrationStatus::StartFailed: return F("start_failed");
    case CalibrationStatus::PlaybackFailed: return F("playback_failed");
    case CalibrationStatus::Timeout: return F("timeout");
    case CalibrationStatus::Aborted: return F("aborted");
  }
  return F("unknown");
}

uint32_t GuitarHeroApp::addSignedUs(uint32_t timestamp, int32_t offset) {
  return timestamp + offset;
}

int32_t GuitarHeroApp::signedUsDelta(uint32_t timestamp,
                                     uint32_t reference) {
  return static_cast<int32_t>(timestamp - reference);
}
