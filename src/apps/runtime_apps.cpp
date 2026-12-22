#include "apps/runtime_apps.h"
#include "apps/audio_band_diagnostic.h"

#include <Arduino.h>
#include <new>

#include "config/audio_config.h"
#include "config/led_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"
#include "patterns/arcade_events.h"
#include "patterns/cosmic_events.h"
#include "patterns/free_bird_easy_5lane_chart.h"

namespace {
constexpr CRGB buttonColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

constexpr CRGB guitarHeroMenuColors[] = {
    CRGB(20, 110, 255),  // Take Me Out
    CRGB(255, 70, 0),    // Free Bird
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

CRGB scaledColor(CRGB color, uint8_t scale) {
  color.nscale8_video(scale);
  return color;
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

void startMusicAnalysis(AppContext& context) {
  auto& meter = audioMeterPattern();
  context.audioState.music = &meter.music();
  if (!meter.startAcquisition(Pins::volumeSlider, Pins::widebandAudioInput)) {
    Serial.println(F("A0_ACQ_FALLBACK,analogRead_path"));
  }
  meter.resetTrackNormalization();
}

void stopMusicAnalysis(AppContext& context) {
  context.audioState.music = nullptr;
  audioMeterPattern().stopAcquisition();
}
}  // namespace

void EqualizerEventApp::begin(AppContext& context) {
  context.panel.clear();
  audioMeter_ = &audioMeterPattern();
  audioMeter_->initializePalette();
  diagnosticTestPending_ = false;
  diagnosticTestActive_ = false;
  diagnosticTestCompletePending_ = false;
  diagnosticTestStage_ = diagnosticStageSilence;
  diagnosticTestStageStartedMs_ = context.nowMs;
  audioMeter_->setDiagnosticTestContext(diagnosticStageSilence,
                                        diagnosticSilenceAttenuation);
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.begin(audioMeterPlaylist(), context.panel, visualContext);
  tracks_.begin(context.audio, AudioConfig::trackCount);
  lastTrackSerial_ = tracks_.trackSerial();
  overlayEvents_.begin(context.panel, visualContext);
  overlaySelector_.reset();
  startMusicAnalysis(context);
}

void EqualizerEventApp::update(AppContext& context) {
  // Transport input cancels the controlled track, then acts on the
  // restored playlist. The Event overlay and Mode button remain available.
  if (bandTest_) {
    for (ControlButton button : {ControlButton::Previous, ControlButton::PausePlay,
                                 ControlButton::Next}) {
      if (context.buttons.changed(button) && context.buttons.pressed(button)) {
        bandTest_->cancel();
        bandTestPending_ = false;
      }
    }
    if (bandTest_->cancelled()) finishBandTest(context);
  }
  if (bandTestPending_) {
    bandTestPending_ = false;
    // The board reserves 8 KiB for its heap and has little free static
    // storage. Reserve one bounded workspace outside the sampling interval.
    bandTest_ = new (std::nothrow) AudioBandDiagnostic;
    if (!bandTest_) {
      Serial.println(F("AUDIO_BAND_ERROR,workspace_unavailable"));
    } else if (!bandTest_->begin(context, *audioMeter_)) {
      delete bandTest_;
      bandTest_ = nullptr;
    }
  }
  const bool diagnosticsEnabled =
      audioMeter_ != nullptr && audioMeter_->diagnosticsEnabled();
  const uint32_t frameStartedUs = diagnosticsEnabled ? micros() : 0;
  if (!bandTest_) {
    updateMusicControls(context, tracks_);
    tracks_.update();
    context.audioState.trackPlaying = context.audio.isPlaying();
  }
  if (tracks_.trackSerial() != lastTrackSerial_ && !diagnosticTestActive_) {
    lastTrackSerial_ = tracks_.trackSerial();
    audioMeter_->resetTrackNormalization();
    audioMeter_->selectNewTrackPalette();
  }
  updateDiagnosticTest(context);
  audioMeter_->setDisplayPaused(!diagnosticTestActive_ && !bandTest_ &&
                               context.audio.isPaused(), context.nowMs);
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  visuals_.update(context.panel, visualContext);
  if (bandTest_ && bandTest_->update(context, *audioMeter_)) finishBandTest(context);
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    if (!bandTest_) audioMeter_->finishBlendLog();
    if (overlayEvents_.ready(context.nowMs)) {
      const OverlayEventPatternId id = overlaySelector_.chooseNext();
      if (overlayEvents_.trigger(context.panel, visualContext, id) && !bandTest_) {
        Serial.print(F("Equalizer overlay started: "));
        Serial.println(overlayEventPatternName(id));
      }
    } else if (!bandTest_) {
      Serial.println(F("Equalizer overlay trigger ignored during dead time"));
    }
  }
  context.panel.beginEventFrame();
  if (overlayEvents_.update(context.panel, visualContext) && !bandTest_) {
    audioMeter_->finishBlendLog();
    Serial.print(F("Equalizer overlay complete: "));
    Serial.println(overlayEventPatternName(overlayEvents_.activeId()));
  }
  context.panel.showComposed();
  if (diagnosticsEnabled) {
    audioMeter_->recordFrameTiming(micros() - frameStartedUs);
    audioMeter_->reportDiagnostics(context.nowMs, context.audio.isPlaying(),
                                   context.audio.isPaused(),
                                   overlayEvents_.active());
  }
  if (diagnosticTestCompletePending_) {
    Serial.println(F("A0_DIAG_TEST_COMPLETE"));
    diagnosticTestCompletePending_ = false;
    audioMeter_->stopDiagnostics();
  }
}

void EqualizerEventApp::finishBandTest(AppContext& context, bool leaving) {
  if (!bandTest_) return;
  bandTest_->finish(context, *audioMeter_, leaving);
  delete bandTest_;
  bandTest_ = nullptr;
}

void EqualizerEventApp::stop(AppContext& context) {
  bandTestPending_ = false;
  finishBandTest(context, true);
  overlayEvents_.cancel();
  abortDiagnosticTest();
  if (audioMeter_ != nullptr) {
    audioMeter_->stopDiagnostics();
    stopMusicAnalysis(context);
  }
  stopCommon(context);
}

void EqualizerEventApp::handleA0DiagnosticsCommand(
    A0DiagnosticsCommand command) {
  if (audioMeter_ == nullptr) {
    Serial.println(F("A0 diagnostics unavailable until Equalizer has started."));
    return;
  }
  if (bandTest_ || bandTestPending_) {
    if (command == A0DiagnosticsCommand::Disable || command == A0DiagnosticsCommand::Reset) {
      if (bandTest_) bandTest_->cancel();
      bandTestPending_ = command == A0DiagnosticsCommand::Reset;
    } else if (bandTest_) {
      bandTest_->status();
    }
    return;
  }
  audioMeter_->finishBlendLog();
  switch (command) {
    case A0DiagnosticsCommand::Enable:
      if (audioMeter_->diagnosticsEnabled()) {
        Serial.println(F("AUDIO_BAND_ERROR,stop_eq_trace_first"));
      } else {
        bandTestPending_ = true;
      }
      break;
    case A0DiagnosticsCommand::Disable:
      abortDiagnosticTest();
      audioMeter_->stopDiagnostics();
      break;
    case A0DiagnosticsCommand::Reset:
      if (audioMeter_->diagnosticsEnabled()) {
        Serial.println(F("A0_DIAG_TEST_BEGIN"));
      }
      audioMeter_->resetDiagnostics();
      if (audioMeter_->diagnosticsEnabled()) {
        diagnosticTestPending_ = true;
        diagnosticTestActive_ = false;
        diagnosticTestCompletePending_ = false;
      }
      break;
    case A0DiagnosticsCommand::Status:
      Serial.print(F("A0 diagnostics: "));
      Serial.println(audioMeter_->diagnosticsEnabled() ? F("ON") : F("OFF"));
      audioMeter_->reportAcquisitionStatus(millis());
      break;
    case A0DiagnosticsCommand::EnvelopeTraceOn:
      audioMeter_->setEnvelopeTraceEnabled(true);
      break;
    case A0DiagnosticsCommand::EnvelopeTraceOff:
      audioMeter_->setEnvelopeTraceEnabled(false);
      break;
    case A0DiagnosticsCommand::EnvelopeTraceStatus:
      Serial.print(F("A0 envelope trace: "));
      Serial.println(audioMeter_->envelopeTraceEnabled() ? F("ON") : F("OFF"));
      break;
    case A0DiagnosticsCommand::BandAnalysisOn:
      audioMeter_->setBandAnalysisEnabled(true);
      break;
    case A0DiagnosticsCommand::BandAnalysisOff:
      audioMeter_->setBandAnalysisEnabled(false);
      break;
    case A0DiagnosticsCommand::BandAnalysisStatus:
      audioMeter_->reportBandAnalysisStatus();
      break;
    case A0DiagnosticsCommand::BandTraceOn:
      audioMeter_->setBandTraceEnabled(true);
      break;
    case A0DiagnosticsCommand::BandTraceOff:
      audioMeter_->setBandTraceEnabled(false);
      break;
    case A0DiagnosticsCommand::BandTraceStatus:
      Serial.print(F("A0 EQ trace: "));
      Serial.println(audioMeter_->bandTraceEnabled() ? F("ON") : F("OFF"));
      break;
    case A0DiagnosticsCommand::BandTest:
      audioMeter_->setBandAnalysisEnabled(true);
      audioMeter_->setBandTraceEnabled(true);
      Serial.println(F("A0_EQ_TEST_BEGIN"));
      audioMeter_->startDiagnostics();
      diagnosticTestPending_ = true;
      diagnosticTestActive_ = false;
      diagnosticTestCompletePending_ = false;
      break;
  }
}

bool EqualizerEventApp::diagnosticVolumeOverrideActive() const {
  return diagnosticTestActive_ || bandTest_ != nullptr;
}

void EqualizerEventApp::updateDiagnosticTest(AppContext& context) {
  if (audioMeter_ == nullptr || !audioMeter_->diagnosticsEnabled()) return;

  if (diagnosticTestPending_) {
    diagnosticTestPending_ = false;
    diagnosticTestActive_ = true;
    diagnosticTestCompletePending_ = false;
    diagnosticTestStage_ = diagnosticStageSilence;
    diagnosticTestStageStartedMs_ = context.nowMs;
    audioMeter_->setDiagnosticTestContext(diagnosticTestStage_,
                                          diagnosticSilenceAttenuation);
    if (context.audio.isPlaying()) context.audio.togglePause();
    Serial.println(F("A0_DIAG_TEST_STAGE,0,silence,255"));
  }

  if (!diagnosticTestActive_) return;

  const uint32_t stageDuration =
      diagnosticTestStage_ == diagnosticStageSilence ? diagnosticSilenceMs
                                                     : diagnosticVolumeStageMs;
  if (context.nowMs - diagnosticTestStageStartedMs_ >= stageDuration) {
    if (diagnosticTestStage_ < diagnosticStageHigh) {
      ++diagnosticTestStage_;
      diagnosticTestStageStartedMs_ = context.nowMs;
      if (tracks_.restartCurrentTrack()) {
        Serial.println(F("A0_DIAG_TEST_RESTART,current_track"));
        lastTrackSerial_ = tracks_.trackSerial();
      }
      const uint8_t attenuation = diagnosticTestAttenuation();
      audioMeter_->setDiagnosticTestContext(diagnosticTestStage_, attenuation);
      Serial.print(F("A0_DIAG_TEST_STAGE,"));
      Serial.print(diagnosticTestStage_);
      Serial.print(F(","));
      if (diagnosticTestStage_ == diagnosticStageLow) {
        Serial.print(F("low"));
      } else if (diagnosticTestStage_ == diagnosticStageMedium) {
        Serial.print(F("medium"));
      } else {
        Serial.print(F("high"));
      }
      Serial.print(F(","));
      Serial.println(attenuation);
    } else {
      diagnosticTestActive_ = false;
      diagnosticTestCompletePending_ = true;
      diagnosticTestStage_ = diagnosticStageComplete;
      audioMeter_->setDiagnosticTestContext(diagnosticStageComplete,
                                            diagnosticSilenceAttenuation);
      if (context.audio.isPlaying()) context.audio.togglePause();
      Serial.println(F("A0_DIAG_TEST_STAGE,4,complete,255"));
      return;
    }
  }

  if (diagnosticTestStage_ == diagnosticStageSilence) {
    if (context.audio.isPlaying()) context.audio.togglePause();
    return;
  }

  const uint8_t attenuation = diagnosticTestAttenuation();
  if (context.audio.isPaused()) {
    context.audio.togglePause();
  } else if (!context.audio.isPlaying()) {
    // The current track ended during the test. ShuffledTrackPlayer will have
    // attempted to advance already; leave the normal player in charge rather
    // than introducing a second track-selection path here.
  }
  context.audioState.appliedAttenuation = attenuation;
  audioMeter_->setAppliedAttenuation(attenuation);
  context.audio.setVolume(attenuation, attenuation);
}

void EqualizerEventApp::abortDiagnosticTest() {
  diagnosticTestPending_ = false;
  diagnosticTestActive_ = false;
  diagnosticTestCompletePending_ = false;
  diagnosticTestStage_ = diagnosticStageSilence;
  diagnosticTestStageStartedMs_ = 0;
  if (audioMeter_ != nullptr) {
    audioMeter_->setDiagnosticTestContext(diagnosticStageSilence,
                                          diagnosticSilenceAttenuation);
  }
}

uint8_t EqualizerEventApp::diagnosticTestAttenuation() const {
  switch (diagnosticTestStage_) {
    case diagnosticStageLow: return diagnosticLowAttenuation;
    case diagnosticStageMedium: return diagnosticMediumAttenuation;
    case diagnosticStageHigh: return diagnosticHighAttenuation;
    default: return diagnosticSilenceAttenuation;
  }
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
  } else if (visualPatternIndex_ == legacyIndex) {
    legacyVisual_.begin(context.panel, visualContext);
    Serial.println(F("Playlist visual: Legacy Bar Mix"));
  } else {
    audioMeterPattern().selectNewTrackPalette();
    Serial.println(F("Playlist visual: Equalizer"));
  }
}

void PlaylistEventApp::begin(AppContext& context) {
  context.panel.clear();
  resetVisualSelection();
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  // Initialize the one shared meter once per mode, never on visual changes.
  audioMeterPattern().begin(context.panel, visualContext);
  tracks_.begin(context.audio, AudioConfig::trackCount);
  lastTrackSerial_ = tracks_.trackSerial();
  context.audioState.trackPlaying = context.audio.isPlaying();
  startMusicAnalysis(context);
  beginVisualPattern(context, chooseNextVisualPattern());
  overlayEvents_.begin(context.panel, visualContext);
  overlaySelector_.reset();
}

void PlaylistEventApp::update(AppContext& context) {
  updateMusicControls(context, tracks_);
  tracks_.update();
  context.audioState.trackPlaying = context.audio.isPlaying();
  auto& meter = audioMeterPattern();
  if (lastTrackSerial_ != tracks_.trackSerial()) {
    lastTrackSerial_ = tracks_.trackSerial();
    meter.resetTrackNormalization();
    if (visualPatternIndex_ == equalizerIndex) meter.selectNewTrackPalette();
  }
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  // Keep the blend and beat grid warm without touching the other visuals' pixels.
  meter.analyze(visualContext);
  if (context.nowMs - visualPatternStartedMs_ >= patternDurationMs) {
    meter.finishBlendLog();
    beginVisualPattern(context, chooseNextVisualPattern());
  }
  if (visualPatternIndex_ < newMusicPatternCount) {
    visuals_.update(context.panel, visualContext);
  } else if (visualPatternIndex_ == legacyIndex) {
    legacyVisual_.update(context.panel, visualContext);
  } else {
    meter.drawBars(context.panel);
  }
  if (context.buttons.changed(ControlButton::Event) &&
      context.buttons.pressed(ControlButton::Event)) {
    meter.finishBlendLog();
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
    meter.finishBlendLog();
    Serial.print(F("Playlist overlay complete: "));
    Serial.println(overlayEventPatternName(overlayEvents_.activeId()));
  }
  context.panel.showComposed();
}

void PlaylistEventApp::stop(AppContext& context) {
  overlayEvents_.cancel();
  stopMusicAnalysis(context);
  stopCommon(context);
}

const EventOnlyApp::EventDescriptor& EventOnlyApp::eventAt(uint8_t index) {
  static const EventDescriptor events[eventCount] = {
      {EventId::Fireworks, "Fireworks", AudioConfig::fireworksAnnouncementCue,
       AudioConfig::fireworksEventTrack, 0, nullptr},
      {EventId::Thunderstorm, "Thunderstorm",
       AudioConfig::thunderstormAnnouncementCue,
       AudioConfig::thunderstormEventTrack,
       AudioConfig::thunderstormVolumeOffsetUnits, nullptr},
      {EventId::BlackHole, "Black Hole", AudioConfig::blackHoleAnnouncementCue,
       AudioConfig::blackHoleEventTrack, AudioConfig::blackHoleVolumeOffsetUnits,
       CosmicEvents::blackHole},
      {EventId::Supernova, "Supernova", AudioConfig::supernovaAnnouncementCue,
       AudioConfig::supernovaEventTrack, AudioConfig::supernovaVolumeOffsetUnits,
       CosmicEvents::supernova},
      {EventId::Jackpot, "Jackpot", AudioConfig::jackpotAnnouncementCue,
       AudioConfig::jackpotEventTrack, AudioConfig::jackpotVolumeOffsetUnits,
       ArcadeEvents::jackpot},
      {EventId::Glitch, "Glitch", AudioConfig::glitchAnnouncementCue,
       AudioConfig::glitchEventTrack, AudioConfig::glitchVolumeOffsetUnits,
       ArcadeEvents::glitch},
      {EventId::Pinball, "Pinball", AudioConfig::pinballAnnouncementCue,
       AudioConfig::pinballEventTrack, AudioConfig::pinballVolumeOffsetUnits, nullptr},
      {EventId::Ripple, "Ripple", AudioConfig::rippleAnnouncementCue,
       nullptr, AudioConfig::rippleVolumeOffsetUnits, nullptr},
  };
  return events[index < eventCount ? index : 0];
}

uint8_t EventOnlyApp::eventIndex(EventId id) const {
  for (uint8_t index = 0; index < eventCount; ++index) {
    if (eventAt(index).id == id) return index;
  }
  return 0;
}

void EventOnlyApp::resetEventState() {
  selectedEvent_ = EventId::Fireworks;
  activeEvent_ = EventId::None;
  lastRandomEvent_ = EventId::None;
  randomizationEnabled_ = false;
  shuffleIndex_ = eventCount;
  for (uint8_t index = 0; index < eventCount; ++index) shuffleOrder_[index] = index;
}

void EventOnlyApp::shuffleEvents() {
  for (uint8_t index = eventCount - 1; index > 0; --index) {
    const uint8_t swapWith = static_cast<uint8_t>(random(index + 1));
    const uint8_t value = shuffleOrder_[index];
    shuffleOrder_[index] = shuffleOrder_[swapWith];
    shuffleOrder_[swapWith] = value;
  }
  if (eventCount > 1 && lastRandomEvent_ != EventId::None &&
      eventAt(shuffleOrder_[0]).id == lastRandomEvent_) {
    const uint8_t value = shuffleOrder_[0];
    shuffleOrder_[0] = shuffleOrder_[1];
    shuffleOrder_[1] = value;
  }
  shuffleIndex_ = 0;
}

EventOnlyApp::EventId EventOnlyApp::nextRandomEvent() {
  if (eventCount == 0) return EventId::None;
  if (shuffleIndex_ >= eventCount) shuffleEvents();
  return eventAt(shuffleOrder_[shuffleIndex_++]).id;
}

uint8_t EventOnlyApp::nextBar() {
  // The single Event button cycles the five origins from left to right.
  const uint8_t bar = nextBar_;
  nextBar_ = (nextBar_ + 1) % LedConfig::barCount;
  return bar;
}

void EventOnlyApp::prepareNextDrop(AudioPlayer& audio) {
  static_assert(sizeof(AudioConfig::rippleSamples) / sizeof(AudioConfig::rippleSamples[0])
                == LedConfig::barCount, "One drop per bar");
  auto& session = interactive_.ripple;
  if (session.prepared >= LedConfig::barCount) return;
  const uint8_t i = session.prepared++;
  audio.prepareSample(session.drops[i], AudioConfig::rippleSamples[i]);
}

bool EventOnlyApp::startEvent(AppContext& context, EventId id) {
  if (id == EventId::None || activeEvent_ != EventId::None) return false;
  const EventDescriptor& descriptor = eventAt(eventIndex(id));
  context.audio.stop();
  context.panel.clear();
  if (id == EventId::Pinball) interactive_.ripple.~RippleSession();
  const bool audioStarted = descriptor.soundtrack && context.audio.play(descriptor.soundtrack);
  // The VS1053 driver has opened the SD file and fed its initial buffer.
  // This is the closest available timestamp to the start of decoding.
  const uint32_t playbackStartMs = audioStarted ? millis() : context.nowMs;
  applyEventVolume(context, id);
  if (id == EventId::Fireworks) {
    fireworks_.trigger(context.nowMs, audioStarted);
  } else if (id == EventId::Thunderstorm) {
    thunderstorm_.trigger(playbackStartMs, audioStarted);
  } else if (id == EventId::Pinball) {
    timedEventStartedMs_ = playbackStartMs;
    nextBar_ = 0;
    new (&interactive_.pinball) Interactive::PinballEvent;
    interactive_.pinball.begin(nextBar());
  } else if (id == EventId::Ripple) {
    RippleSession& session = interactive_.ripple;
    session.waves.begin(context.nowMs);
    session.waves.press(context.nowMs);
    session.waves.update(context.panel, context.nowMs);
    // Normally all five handles were prepared during idle frames. Cover
    // a trigger immediately after Pinball before entering active playback.
    if (session.prepared < LedConfig::barCount) {
      context.panel.showIfDirty();
      while (session.prepared < LedConfig::barCount) prepareNextDrop(context.audio);
    }
  } else if (descriptor.renderTimed) {
    timedEventStartedMs_ = playbackStartMs;
  }
  activeEvent_ = id;
  selectedEvent_ = id;
  lastRandomEvent_ = id;
  idleStandby_ = true;
  Serial.print(F("Event started: "));
  Serial.print(descriptor.name);
  if (id == EventId::Ripple) Serial.println(F(" (interactive drops)"));
  else Serial.println(audioStarted ? F(" (audio ok)") : F(" (audio unavailable)"));
  return true;
}

bool EventOnlyApp::startSelectedEvent(AppContext& context) {
  const EventId id = randomizationEnabled_ ? nextRandomEvent() : selectedEvent_;
  return startEvent(context, id);
}

bool EventOnlyApp::announceSelection(AppContext& context) {
  if (selectedEvent_ == EventId::None) return false;
  context.audio.stop();
  const EventDescriptor& descriptor = eventAt(eventIndex(selectedEvent_));
  const bool started = context.audio.play(descriptor.announcement);
  Serial.print(F("Event selected: "));
  Serial.println(descriptor.name);
  return started;
}

void EventOnlyApp::restoreNormalVolume(AppContext& context) {
  const uint8_t attenuation = context.audioState.appliedAttenuation;
  context.audio.setVolume(attenuation, attenuation);
}

void EventOnlyApp::applyEventVolume(AppContext& context, EventId id) {
  const EventDescriptor& descriptor = eventAt(eventIndex(id));
  const int16_t adjusted = constrain(
      static_cast<int16_t>(context.audioState.appliedAttenuation) +
          descriptor.volumeOffsetUnits,
      0, 80);
  context.audio.setVolume(static_cast<uint8_t>(adjusted),
                          static_cast<uint8_t>(adjusted));
}

void EventOnlyApp::updateActiveEvent(AppContext& context, bool eventPressed) {
  bool complete = false;
  if (activeEvent_ == EventId::Fireworks) {
    if (eventPressed && fireworks_.spawnOverlay(context.nowMs)) {
      Serial.println(F("Silent overlay firework spawned"));
    } else if (eventPressed) {
      Serial.println(F("Active event retrigger ignored"));
    }
    complete = fireworks_.update(context.panel, context.nowMs,
                                 context.audio.isPlaying());
  } else if (activeEvent_ == EventId::Pinball) {
    applyEventVolume(context, activeEvent_);
    complete = interactive_.pinball.update(context.panel, context.nowMs - timedEventStartedMs_,
                                            eventPressed ? nextBar() : -1);
    if (!complete) context.audio.update();
  } else if (activeEvent_ == EventId::Ripple) {
    auto& waves = interactive_.ripple.waves;
    if (eventPressed) waves.press(context.nowMs);
    if (AudioConfig::rippleVolumeOffsetUnits) applyEventVolume(context, activeEvent_);
    complete = waves.update(context.panel, context.nowMs);
    if (!complete) context.audio.update();
  } else if (activeEvent_ == EventId::Thunderstorm) {
    // FullSystem reapplies the physical knob setting when it changes. Keep
    // this event-specific offset active for the remainder of the soundtrack.
    applyEventVolume(context, activeEvent_);
    complete = thunderstorm_.update(context.panel, context.nowMs,
                                    context.audio.isPlaying());
  } else {
    const EventDescriptor& event = eventAt(eventIndex(activeEvent_));
    if (event.volumeOffsetUnits != 0) {
      applyEventVolume(context, activeEvent_);
    }
    complete = !event.renderTimed ||
               event.renderTimed(context.panel, context.nowMs - timedEventStartedMs_);
    // Top up the decoder between rendering and the 300-LED transmission.
    if (!complete) context.audio.update();
  }
  if (complete) {
    restoreNormalVolume(context);
    context.audio.stop();
    releaseEvent();
    // The post-event standby timeout begins when the event actually ends,
    // not when Event was pressed. This keeps the panel dark for the full
    // configured interval after the final visual/audio content.
    lastAcceptedInputMs_ = context.nowMs;
    Serial.println(F("Event complete"));
  }
}

void EventOnlyApp::showEventFrame(AppContext& context) {
  context.panel.showIfDirty();
  // Spread SD directory reads over idle frames, outside event playback.
  if (activeEvent_ == EventId::None) prepareNextDrop(context.audio);
  if (activeEvent_ != EventId::Ripple) return;
  const int8_t sample = interactive_.ripple.waves.takeSample(context.nowMs);
  if (sample >= 0) context.audio.playSample(interactive_.ripple.drops[sample]);
}

void EventOnlyApp::releaseEvent() {
  if (activeEvent_ == EventId::Pinball) new (&interactive_.ripple) RippleSession;
  activeEvent_ = EventId::None;
}

void EventOnlyApp::cancelActiveEvent(AppContext& context) {
  fireworks_.cancel();
  thunderstorm_.cancel();
  restoreNormalVolume(context);
  context.audio.stop();
  releaseEvent();
  context.panel.clear();
}

void EventOnlyApp::begin(AppContext& context) {
  context.audio.stop();
  context.panel.clear();
  context.panel.clearBarOverlays();
  fireworks_.begin(context.panel);
  thunderstorm_.begin(context.panel);
  resetEventState();
  new (&interactive_.ripple) RippleSession;
  tetrisIdle_.begin(context.panel, context.nowMs);
  lastAcceptedInputMs_ = context.nowMs;
  idleStandby_ = false;
  context.panel.showIfDirty();
  Serial.println(F("Event Mode: Tetris idle home ready; Fireworks selected; randomization off"));
}

void EventOnlyApp::update(AppContext& context) {
  if (activeEvent_ != EventId::None) {
    const bool previousPressed =
        context.buttons.changed(ControlButton::Previous) &&
        context.buttons.pressed(ControlButton::Previous);
    const bool nextPressed = context.buttons.changed(ControlButton::Next) &&
                             context.buttons.pressed(ControlButton::Next);
    const bool pausePressed =
        context.buttons.changed(ControlButton::PausePlay) &&
        context.buttons.pressed(ControlButton::PausePlay);

    // Menu navigation takes priority over the running event. The event is
    // cancelled first so its soundtrack cannot overlap the menu callout.
    if (previousPressed || nextPressed || pausePressed) {
      cancelActiveEvent(context);
      lastAcceptedInputMs_ = context.nowMs;
      if (previousPressed || nextPressed) {
        if (!randomizationEnabled_) {
          const uint8_t current = eventIndex(selectedEvent_);
          selectedEvent_ = eventAt(static_cast<uint8_t>(
              (current + (previousPressed ? eventCount - 1U : 1U)) %
              eventCount)).id;
          announceSelection(context);
        } else {
          Serial.println(F("Event selection ignored while randomized"));
        }
      } else {
        randomizationEnabled_ = !randomizationEnabled_;
        context.audio.stop();
        context.audio.play(randomizationEnabled_
                               ? AudioConfig::eventRandomizeOnCue
                               : AudioConfig::eventRandomizeOffCue);
        Serial.println(randomizationEnabled_ ? F("Event randomization on")
                                             : F("Event randomization off"));
      }
      context.panel.showIfDirty();
      return;
    }

    const bool eventPressed = context.buttons.changed(ControlButton::Event) &&
                              context.buttons.pressed(ControlButton::Event);
    if (eventPressed && activeEvent_ != EventId::Fireworks &&
        activeEvent_ != EventId::Pinball && activeEvent_ != EventId::Ripple) {
      Serial.println(F("Active event retrigger ignored"));
    }
    updateActiveEvent(context, eventPressed);
    showEventFrame(context);
    return;
  }

  const bool eventPressed = context.buttons.changed(ControlButton::Event) &&
                            context.buttons.pressed(ControlButton::Event);
  const bool previousPressed =
      context.buttons.changed(ControlButton::Previous) &&
      context.buttons.pressed(ControlButton::Previous);
  const bool nextPressed = context.buttons.changed(ControlButton::Next) &&
                           context.buttons.pressed(ControlButton::Next);
  const bool pausePressed =
      context.buttons.changed(ControlButton::PausePlay) &&
      context.buttons.pressed(ControlButton::PausePlay);
  if (eventPressed || previousPressed || nextPressed || pausePressed) {
    lastAcceptedInputMs_ = context.nowMs;
  }

  if (eventPressed) {
    startSelectedEvent(context);
  } else if (previousPressed || nextPressed) {
    if (!randomizationEnabled_) {
      const uint8_t current = eventIndex(selectedEvent_);
      selectedEvent_ = eventAt(static_cast<uint8_t>(
          (current + (previousPressed ? eventCount - 1U : 1U)) % eventCount)).id;
      announceSelection(context);
    } else {
      Serial.println(F("Event selection ignored while randomized"));
    }
  } else if (pausePressed) {
    randomizationEnabled_ = !randomizationEnabled_;
    context.audio.stop();
    context.audio.play(randomizationEnabled_ ? AudioConfig::eventRandomizeOnCue
                                             : AudioConfig::eventRandomizeOffCue);
    Serial.println(randomizationEnabled_ ? F("Event randomization on")
                                         : F("Event randomization off"));
  }

  if (activeEvent_ == EventId::None) {
    if (idleStandby_) {
      if (context.nowMs - lastAcceptedInputMs_ >= idleReturnDelayMs) {
        idleStandby_ = false;
        tetrisIdle_.begin(context.panel, context.nowMs);
        Serial.println(F("Event Mode: Tetris idle home resumed"));
      } else {
        context.panel.clear();
      }
    } else {
      tetrisIdle_.update(context.panel, context.nowMs);
    }
  }
  showEventFrame(context);
}

void EventOnlyApp::stop(AppContext& context) {
  cancelActiveEvent(context);
  interactive_.ripple.~RippleSession();
  tetrisIdle_.stop(context.panel);
  idleStandby_ = true;
  stopCommon(context);
}

const GuitarHeroApp::SongDescriptor& GuitarHeroApp::songAt(uint8_t index) {
  static const SongDescriptor catalog[songCount] = {
      {"Take Me Out", "Franz Ferdinand", AudioConfig::guitarHeroTakeMeOutTrack,
       AudioConfig::guitarHeroTakeMeOutPreviewTrack, 8700, 8600,
       TakeMeOutEasy5Lane::kAudioDurationMs,
       TakeMeOutEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(TakeMeOutEasy5Lane::kNoteCount),
       TakeMeOutEasy5Lane::kNotes,
       GuitarHeroStage1::takeMeOutChartTimeScaleNumerator,
       GuitarHeroStage1::chartTimeScaleDenominator, 6},
      {"Free Bird", "Lynyrd Skynyrd", AudioConfig::guitarHeroFreeBirdTrack,
       AudioConfig::guitarHeroFreeBirdPreviewTrack, 8701, 8601,
       FreeBirdEasy5Lane::kAudioDurationMs,
       FreeBirdEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(FreeBirdEasy5Lane::kNoteCount),
       FreeBirdEasy5Lane::kNotes, GuitarHeroStage1::chartTimeScaleDenominator,
       GuitarHeroStage1::chartTimeScaleDenominator,
       static_cast<uint8_t>(FreeBirdEasy5Lane::kPhraseCount)},
  };
  return catalog[index < songCount ? index : 0];
}

const GuitarHeroApp::StarPowerPhrase& GuitarHeroApp::phraseAt(
    uint8_t songIndex, uint8_t phraseIndex) {
  // Take Me Out has no source MIDI with verified Star Power markers in the
  // repository; these remain its existing explicit note ranges.
  static const StarPowerPhrase takeMeOutPhrases[6] = {
      {72, 79, 31508, 34459},
      {142, 149, 62178, 65623},
      {204, 211, 90157, 93462},
      {290, 297, 129758, 132776},
      {350, 357, 159969, 163159},
      {430, 437, 197227, 200715},
  };
  // Free Bird phrase times are copied from the supplied CSV. They match the
  // first onset and final release of each inclusive chart-index range.
  static const StarPowerPhrase freeBirdPhrases[19] = {
      {22, 28, 25613, 29561},
      {65, 71, 51958, 58686},
      {97, 99, 82628, 84400},
      {125, 128, 115155, 120916},
      {162, 169, 141002, 145176},
      {206, 210, 170394, 173586},
      {250, 253, 211807, 214965},
      {273, 276, 234848, 236736},
      {321, 325, 266118, 268822},
      {381, 387, 292394, 294847},
      {466, 469, 322025, 323219},
      {542, 546, 346430, 347916},
      {630, 643, 373981, 378901},
      {669, 673, 387396, 388985},
      {735, 741, 410984, 412517},
      {833, 841, 442782, 445888},
      {901, 910, 467796, 471372},
      {995, 1003, 503136, 506667},
      {1063, 1065, 526942, 527732},
  };
  if (songIndex == 1) {
    return freeBirdPhrases[phraseIndex < 19 ? phraseIndex : 0];
  }
  return takeMeOutPhrases[phraseIndex < 6 ? phraseIndex : 0];
}

void GuitarHeroApp::begin(AppContext& context) {
  context.buttonLeds.setSuppressed(false);
  // App 4 does not depend on the A0 audio-analysis input. Keep the existing
  // pseudo-random visual seed without touching the audio feedback pin.
  randomSeed(micros());
  context.audio.stop();
  context.panel.clear();
  calibrationState_ = CalibrationState::Inactive;
  calibrationCodeStep_ = 0;
  calibrationCodeDeadlineMs_ = 0;
  selectedSong_ = 0;
  resetGameplay();
  enterMenu(context, true);
  Serial.println(F("Guitar Hero app started; song menu ready."));
}

void GuitarHeroApp::update(AppContext& context) {
  if (calibrationState_ != CalibrationState::Inactive) {
    updateCalibration(context);
    return;
  }

  // The calibration implementation remains available in source but its
  // hidden entry gesture is deliberately unwired for the current firmware.
  if (calibrationEntryEnabled && updateCalibrationEntryCode(context)) return;

  switch (gameState_) {
    case GameState::SongMenu:
    case GameState::PreviewPlaying:
      updateMenu(context);
      return;
    case GameState::ConfirmStartup:
      if (cueFinished(context)) beginStartup(context);
      return;
    case GameState::Startup:
      updateStartup(context);
      return;
    case GameState::PreRoll:
      updatePreRoll(context);
      return;
    case GameState::Playing:
      updateGameplay(context);
      return;
    case GameState::Failure:
      updateFailure(context);
      return;
    case GameState::Victory:
      updateVictory(context);
      return;
    case GameState::Rating:
      updateRating(context);
      return;
  }
}

void GuitarHeroApp::stop(AppContext& context) {
  abortCalibrationForStop();
  context.audio.stop();
  stage1_.stop(context.panel);
  context.buttonLeds.setSuppressed(false);
  stopCommon(context);
}

void GuitarHeroApp::updateButtonLeds(AppContext& context) {
  if (calibrationState_ != CalibrationState::Inactive ||
      gameState_ == GameState::Failure || gameState_ == GameState::Victory ||
      gameState_ == GameState::Rating) {
    context.buttonLeds.clear();
    return;
  }

  if (gameState_ == GameState::SongMenu ||
      gameState_ == GameState::PreviewPlaying ||
      gameState_ == GameState::ConfirmStartup) {
    context.buttonLeds.set(ButtonLed::Event, true);
    context.buttonLeds.set(ButtonLed::Previous, songCount > 1);
    context.buttonLeds.set(ButtonLed::PausePlay, true);
    context.buttonLeds.set(ButtonLed::Next, songCount > 1);
    context.buttonLeds.set(ButtonLed::Mode, true);
    return;
  }

  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    const bool on = !context.buttons.pressed(static_cast<ControlButton>(index));
    context.buttonLeds.set(static_cast<ButtonLed>(index), on);
  }
}

bool GuitarHeroApp::menuScreenActive() const {
  return gameState_ == GameState::SongMenu ||
         gameState_ == GameState::PreviewPlaying;
}

void GuitarHeroApp::enterMenu(AppContext& context, bool startPreview) {
  context.audio.stop();
  stage1_.stop(context.panel);
  context.panel.clear();
  context.panel.clearBarOverlays();
  gameState_ = GameState::SongMenu;
  stateStartedMs_ = context.nowMs;
  inputArmed_ = allButtonsReleased(context);
  menuPreviewPlaying_ = false;
  menuPreviewPending_ = startPreview;
  menuPreviewDueMs_ = context.nowMs;
  if (startPreview) startMenuPreview(context);
  renderMenu(context);
}

void GuitarHeroApp::startMenuPreview(AppContext& context) {
  menuPreviewPending_ = false;
  context.audio.stop();
  menuPreviewPlaying_ = context.audio.play(songAt(selectedSong_).previewTrack);
  menuPreviewStartedMs_ = context.nowMs;
  gameState_ = menuPreviewPlaying_ ? GameState::PreviewPlaying
                                   : GameState::SongMenu;
  if (!menuPreviewPlaying_) {
    Serial.println(F("Guitar Hero preview unavailable; menu remains active."));
  } else {
    Serial.print(F("Guitar Hero preview started: "));
    Serial.print(songAt(selectedSong_).previewTrackId);
    Serial.print(F(".mp3 ("));
    Serial.print(songAt(selectedSong_).title);
    Serial.println(F(")"));
  }
  renderMenu(context);
}

void GuitarHeroApp::updateMenu(AppContext& context) {
  if (gameState_ == GameState::PreviewPlaying &&
      (!context.audio.isPlaying() ||
       context.nowMs - menuPreviewStartedMs_ >= menuPreviewTimeoutMs)) {
    if (context.audio.isPlaying()) context.audio.stop();
    menuPreviewPlaying_ = false;
    gameState_ = GameState::SongMenu;
    Serial.println(F("Guitar Hero preview complete."));
  }

  if (!inputArmed_) {
    inputArmed_ = allButtonsReleased(context);
  }

  if (inputArmed_) {
    if (context.buttons.changed(ControlButton::Event) &&
        context.buttons.pressed(ControlButton::Event)) {
      startMenuPreview(context);
      return;
    }
    if (context.buttons.changed(ControlButton::Previous) &&
        context.buttons.pressed(ControlButton::Previous) && songCount > 1) {
      stopMenuPreview(context);
      selectedSong_ = selectedSong_ == 0 ? songCount - 1 : selectedSong_ - 1;
      menuPreviewPending_ = true;
      menuPreviewDueMs_ = context.nowMs + menuPreviewDelayMs;
    }
    if (context.buttons.changed(ControlButton::Next) &&
        context.buttons.pressed(ControlButton::Next) && songCount > 1) {
      stopMenuPreview(context);
      selectedSong_ = static_cast<uint8_t>((selectedSong_ + 1) % songCount);
      menuPreviewPending_ = true;
      menuPreviewDueMs_ = context.nowMs + menuPreviewDelayMs;
    }
    if (context.buttons.changed(ControlButton::PausePlay) &&
        context.buttons.pressed(ControlButton::PausePlay)) {
      beginConfirmation(context);
      return;
    }
  }

  if (menuPreviewPending_ &&
      static_cast<int32_t>(context.nowMs - menuPreviewDueMs_) >= 0) {
    startMenuPreview(context);
    return;
  }
  renderMenu(context);
}

void GuitarHeroApp::stopMenuPreview(AppContext& context) {
  if (menuPreviewPlaying_) context.audio.stop();
  menuPreviewPlaying_ = false;
  menuPreviewPending_ = false;
  gameState_ = GameState::SongMenu;
}

void GuitarHeroApp::beginConfirmation(AppContext& context) {
  stopMenuPreview(context);
  gameState_ = GameState::ConfirmStartup;
  stateStartedMs_ = context.nowMs;
  inputArmed_ = false;
  context.panel.clear();
  startCue(context, AudioConfig::guitarHeroConfirmTrack);
  Serial.println(F("Guitar Hero song confirmed; confirmation cue started."));
}

void GuitarHeroApp::beginStartup(AppContext& context) {
  context.audio.stop();
  resetGameplay();
  gameState_ = GameState::Startup;
  stateStartedMs_ = context.nowMs;
  startupSequenceStartedMs_ = context.nowMs;
  context.panel.clear();
  startupAudioPlaying_ = context.audio.play(AudioConfig::guitarHeroIntroTrack);
  introTrackFinished_ = !startupAudioPlaying_;
  Serial.println(F("Guitar Hero startup cue and target reveal started."));
}

void GuitarHeroApp::updateStartup(AppContext& context) {
  if (startupAudioPlaying_ && !context.audio.isPlaying()) {
    startupAudioPlaying_ = false;
    introTrackFinished_ = true;
    Serial.println(F("Guitar Hero startup track complete"));
  }

  const uint32_t elapsed = context.nowMs - startupSequenceStartedMs_;
  const bool revealComplete =
      elapsed >= targetRowDelayMs + targetRowSequenceMs;
  if (!revealComplete) {
    if (elapsed >= targetRowDelayMs) {
      const uint8_t litTargets = min<uint8_t>(
          gameplayButtonCount,
          1 + (elapsed - targetRowDelayMs) / targetLightStepMs);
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

  if (introTrackFinished_) beginSongPreRoll(context);
}

void GuitarHeroApp::beginSongPreRoll(AppContext& context) {
  const SongDescriptor& song = songAt(selectedSong_);
  preRollStartedMs_ = context.nowMs;
  songZeroMs_ = addSignedMs(
      context.nowMs + GuitarHeroStage1::preRollMs,
      GuitarHeroStage1::chartOriginOffsetMs);
  audioStartFailureReported_ = false;
  gameState_ = GameState::PreRoll;
  stateStartedMs_ = context.nowMs;
  stage1_.setStarPowerVisual(false, 0, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  const GuitarHeroStage1::ChartDefinition chart = {
      song.chartNotes, song.chartCount, song.lastReleaseMs,
      song.chartTimeScaleNumerator, song.chartTimeScaleDenominator};
  stage1_.begin(context.panel, context.buttons, context.nowMs, songZeroMs_,
                chart);
  Serial.print(F("Guitar Hero "));
  Serial.print(song.title);
  Serial.println(F(" visual pre-roll started."));
}

void GuitarHeroApp::updatePreRoll(AppContext& context) {
  const SongDescriptor& song = songAt(selectedSong_);
  stage1_.setStarPowerVisual(false, 0, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  stage1_.update(context.panel, context.buttons, context.nowMs,
                 signedTimeDelta(context.nowMs, songZeroMs_));
  if (context.nowMs - preRollStartedMs_ < GuitarHeroStage1::preRollMs) return;

  songZeroMs_ = addSignedMs(context.nowMs,
                            GuitarHeroStage1::chartOriginOffsetMs);
  stage1_.setChartZeroMs(songZeroMs_);
  const int32_t chartTime = signedTimeDelta(context.nowMs, songZeroMs_);
  stage1_.update(context.panel, context.buttons, context.nowMs, chartTime);
  if (!context.audio.play(song.fullTrack)) {
    Serial.println(F("Guitar Hero full-song playback failed; returning to menu."));
    enterMenu(context, true);
    return;
  }
  gameState_ = GameState::Playing;
  stateStartedMs_ = context.nowMs;
  Serial.print(F("Guitar Hero playback started: song="));
  Serial.print(song.title);
  Serial.print(F(", full_track_id="));
  Serial.print(song.fullTrackId);
  Serial.print(F(", chart_count="));
  Serial.print(song.chartCount);
  Serial.print(F(", timing_request_ms="));
  Serial.print(context.nowMs);
  Serial.print(F(", chart_origin_ms="));
  Serial.print(songZeroMs_);
  Serial.print(F(", audio_offset_ms="));
  Serial.print(GuitarHeroStage1::audioStartLatencyMs);
  Serial.print(F(", system_sync_offset_ms="));
  Serial.print(GuitarHeroStage1::systemSyncOffsetMs);
  Serial.print(F(", effective_chart_origin_offset_ms="));
  Serial.print(GuitarHeroStage1::chartOriginOffsetMs);
  Serial.print(F(", chart_time_scale="));
  Serial.print(song.chartTimeScaleNumerator);
  Serial.print(F("/"));
  Serial.println(song.chartTimeScaleDenominator);
}

void GuitarHeroApp::updateGameplay(AppContext& context) {
  const int32_t chartTime = signedTimeDelta(context.nowMs, songZeroMs_);
  updateStarPowerVisual(context);
  stage1_.update(context.panel, context.buttons, context.nowMs, chartTime);
  consumeGameplayOutcomes(context);
  if (health_ == 0 && !developmentMode_) {
    beginFailure(context);
    return;
  }

  if (!context.audio.isPlaying()) {
    playbackEndedMs_ = context.nowMs;
    if (stage1_.isComplete() &&
        chartTime >= static_cast<int32_t>(stage1_.effectiveLastReleaseMs())) {
      beginVictory(context);
    } else {
      Serial.println(F("Guitar Hero playback ended before chart completion; returning to menu."));
      enterMenu(context, true);
    }
  }
}

void GuitarHeroApp::beginFailure(AppContext& context) {
  context.audio.stop();
  stage1_.stop(context.panel);
  starPowerActive_ = false;
  gameState_ = GameState::Failure;
  stateStartedMs_ = context.nowMs;
  inputArmed_ = false;
  startCue(context, AudioConfig::guitarHeroFailureTrack);
  Serial.println(F("Guitar Hero failure: health reached zero."));
}

void GuitarHeroApp::beginVictory(AppContext& context) {
  context.audio.stop();
  stage1_.stop(context.panel);
  starPowerActive_ = false;
  gameState_ = GameState::Victory;
  stateStartedMs_ = context.nowMs;
  inputArmed_ = false;
  startCue(context, AudioConfig::guitarHeroVictoryTrack);
  Serial.println(F("Guitar Hero victory: full chart completed."));
}

void GuitarHeroApp::beginRating(AppContext& context) {
  gameState_ = GameState::Rating;
  stateStartedMs_ = context.nowMs;
  inputArmed_ = false;
  startCue(context, AudioConfig::guitarHeroRatingTrack);
  renderRating(context);
}

void GuitarHeroApp::updateFailure(AppContext& context) {
  renderFailure(context);
  if (context.nowMs - stateStartedMs_ >= failureAnimationMs &&
      cueFinished(context)) {
    enterMenu(context, true);
  }
}

void GuitarHeroApp::updateVictory(AppContext& context) {
  renderVictory(context);
  if (context.nowMs - stateStartedMs_ >= victoryAnimationMs &&
      cueFinished(context)) {
    beginRating(context);
  }
}

void GuitarHeroApp::updateRating(AppContext& context) {
  renderRating(context);
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  if (elapsed >= ratingFlourishMs && !resultsLogged_) {
    resultsLogged_ = true;
    Serial.print(F("Guitar Hero result: score="));
    Serial.print(score_);
    Serial.print(F(", successes="));
    Serial.print(successfulNotes_);
    Serial.print(F(", misses="));
    Serial.print(missedNotes_);
    Serial.print(F(", extras="));
    Serial.print(extraPresses_);
    Serial.print(F(", accuracy="));
    Serial.print(successfulNotes_);
    Serial.print(F("/"));
    Serial.print(resolvedNotes_);
    Serial.print(F(", stars="));
    Serial.print(ratingStars());
    Serial.print(F(", max_streak="));
    Serial.println(maxStreak_);
  }
  if (elapsed >= ratingFlourishMs + ratingHoldMs && cueFinished(context)) {
    enterMenu(context, true);
  }
}

bool GuitarHeroApp::startCue(AppContext& context, const char* filename) {
  context.audio.stop();
  cueStartedMs_ = context.nowMs;
  cuePlaying_ = context.audio.play(filename);
  if (!cuePlaying_) {
    Serial.print(F("Guitar Hero cue failed: "));
    Serial.println(filename);
  }
  return cuePlaying_;
}

bool GuitarHeroApp::cueFinished(const AppContext& context) const {
  if (!cuePlaying_ || !context.audio.isPlaying()) return true;
  uint32_t timeoutMs = 8000;
  if (gameState_ == GameState::ConfirmStartup) timeoutMs = 5000;
  else if (gameState_ == GameState::Failure) timeoutMs = 4500;
  else if (gameState_ == GameState::Rating) timeoutMs = 4000;
  return context.nowMs - cueStartedMs_ >= timeoutMs;
}

bool GuitarHeroApp::allButtonsReleased(const AppContext& context) const {
  for (uint8_t index = 0; index < ButtonInputs::buttonCount; ++index) {
    if (context.buttons.pressed(static_cast<ControlButton>(index))) return false;
  }
  return true;
}

void GuitarHeroApp::resetGameplay() {
  health_ = maximumHealth;
  resolvedNotes_ = 0;
  successfulNotes_ = 0;
  missedNotes_ = 0;
  extraPresses_ = 0;
  score_ = 0;
  streak_ = 0;
  maxStreak_ = 0;
  playbackEndedMs_ = 0;
  for (uint8_t index = 0; index < maxStarPowerPhrases; ++index) {
    phraseProgress_[index] = 0;
    phraseFailed_[index] = false;
    phraseSkipped_[index] = false;
  }
  starPowerActive_ = false;
  starPowerStartedMs_ = 0;
  starPowerStartedChartMs_ = 0;
  activePhrase_ = 0;
  droppedOutcomeCount_ = 0;
  resultsLogged_ = false;
}

void GuitarHeroApp::consumeGameplayOutcomes(AppContext& context) {
  GuitarHeroStage1::Outcome outcomes[16];
  const uint8_t count = stage1_.consumeOutcomes(outcomes, 16);
  for (uint8_t index = 0; index < count; ++index) {
    const GuitarHeroStage1::Outcome& outcome = outcomes[index];
    switch (outcome.type) {
      case GuitarHeroStage1::OutcomeType::Success:
        applySuccess(context, outcome.chartIndex);
        break;
      case GuitarHeroStage1::OutcomeType::Failure:
        applyFailure(outcome.chartIndex);
        break;
      case GuitarHeroStage1::OutcomeType::ExtraPress:
        applyExtraPress();
        break;
    }
  }
  droppedOutcomeCount_ = stage1_.droppedOutcomeCount();
}

void GuitarHeroApp::applySuccess(AppContext& context, uint16_t chartIndex) {
  ++resolvedNotes_;
  ++successfulNotes_;
  const uint16_t gain = starPowerActive_ ? starPowerHitHealthGain
                                         : hitHealthGain;
  health_ = min<uint16_t>(maximumHealth, health_ + gain);
  score_ += starPowerActive_ ? 200UL : 100UL;
  ++streak_;
  maxStreak_ = max<uint16_t>(maxStreak_, streak_);
  if (updateStarPowerPhrase(chartIndex, true) && !starPowerActive_) {
    activateStarPower(context);
  }
}

void GuitarHeroApp::applyFailure(uint16_t chartIndex) {
  ++resolvedNotes_;
  ++missedNotes_;
  health_ = health_ > missHealthLoss ? health_ - missHealthLoss : 0;
  streak_ = 0;
  updateStarPowerPhrase(chartIndex, false);
}

void GuitarHeroApp::applyExtraPress() {
  ++extraPresses_;
  health_ = health_ > extraPressHealthLoss ? health_ - extraPressHealthLoss : 0;
  streak_ = 0;
}

bool GuitarHeroApp::updateStarPowerPhrase(uint16_t chartIndex, bool success) {
  const uint8_t phraseCount = songAt(selectedSong_).phraseCount;
  for (uint8_t index = 0; index < phraseCount; ++index) {
    const StarPowerPhrase& phrase = phraseAt(selectedSong_, index);
    if (chartIndex < phrase.firstChartIndex ||
        chartIndex > phrase.lastChartIndex) {
      continue;
    }

    if (starPowerActive_) {
      phraseSkipped_[index] = true;
      return false;
    }
    if (!success || phraseFailed_[index] || phraseSkipped_[index]) {
      phraseFailed_[index] = true;
      return false;
    }

    const uint8_t expected = static_cast<uint8_t>(
        phrase.firstChartIndex + phraseProgress_[index]);
    if (chartIndex != expected) {
      phraseFailed_[index] = true;
      return false;
    }

    ++phraseProgress_[index];
    const uint8_t length = static_cast<uint8_t>(
        phrase.lastChartIndex - phrase.firstChartIndex + 1U);
    return phraseProgress_[index] >= length;
  }
  return false;
}

void GuitarHeroApp::activateStarPower(AppContext& context) {
  starPowerActive_ = true;
  starPowerStartedMs_ = context.nowMs;
  starPowerStartedChartMs_ = signedTimeDelta(context.nowMs, songZeroMs_);
  activePhrase_ = 0;
  stage1_.setStarPowerVisual(true, 255, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  Serial.print(F("Guitar Hero Star Power activated at chart_ms="));
  Serial.println(starPowerStartedChartMs_);
}

void GuitarHeroApp::updateStarPowerVisual(AppContext& context) {
  const int32_t chartTime = signedTimeDelta(context.nowMs, songZeroMs_);
  if (starPowerActive_) {
    const int32_t elapsed = chartTime - starPowerStartedChartMs_;
    if (elapsed >= 10000) {
      starPowerActive_ = false;
      stage1_.setStarPowerVisual(false, 0, context.nowMs);
      Serial.println(F("Guitar Hero Star Power expired."));
    } else {
      uint8_t scale = 255;
      if (elapsed >= 8000) {
        scale = static_cast<uint8_t>((10000 - elapsed) * 255L / 2000L);
      }
      stage1_.setStarPowerVisual(true, scale, context.nowMs);
      stage1_.setStarPowerPhrase(0, 0, false);
      return;
    }
  }

  bool phraseVisible = false;
  const SongDescriptor& song = songAt(selectedSong_);
  for (uint8_t index = 0; index < song.phraseCount; ++index) {
    const StarPowerPhrase& phrase = phraseAt(selectedSong_, index);
    const int32_t leadIn = static_cast<int32_t>(
        GuitarHeroStage1::scaleChartTimeMs(
            phrase.firstTimeMs, song.chartTimeScaleNumerator,
            song.chartTimeScaleDenominator)) -
        GuitarHeroStage1::travelTimeMs;
    if (!phraseFailed_[index] && !phraseSkipped_[index] &&
        chartTime >= leadIn &&
        chartTime <= static_cast<int32_t>(
                         GuitarHeroStage1::scaleChartTimeMs(
                             phrase.lastTimeMs, song.chartTimeScaleNumerator,
                             song.chartTimeScaleDenominator) +
                         700U)) {
      activePhrase_ = index;
      stage1_.setStarPowerPhrase(phrase.firstChartIndex,
                                 phrase.lastChartIndex, true);
      phraseVisible = true;
      break;
    }
  }
  if (!phraseVisible) {
    activePhrase_ = 0;
    stage1_.setStarPowerPhrase(0, 0, false);
  }
  stage1_.setStarPowerVisual(false, 0, context.nowMs);
}

uint8_t GuitarHeroApp::ratingStars() const {
  if (resolvedNotes_ == 0) return 1;
  const uint32_t successes = successfulNotes_;
  const uint32_t total = resolvedNotes_;
  if (successes * 100UL < total * 60UL) return 1;
  if (successes * 100UL < total * 70UL) return 2;
  if (successes * 100UL < total * 80UL) return 3;
  if (successes * 100UL < total * 95UL) return 4;
  return 5;
}

void GuitarHeroApp::renderBarRange(LedPanel& panel, uint8_t bar,
                                   int16_t first, int16_t last,
                                   const CRGB& color) {
  if (bar >= LedConfig::barCount || first > last || last < 0 || first >= 60) {
    return;
  }
  first = max<int16_t>(0, first);
  last = min<int16_t>(59, last);
  for (int16_t row = first; row <= last; ++row) {
    panel.setBarPixel(bar, static_cast<uint16_t>(row), color);
  }
}

void GuitarHeroApp::renderMenu(AppContext& context) {
  context.panel.clear();
  for (uint8_t index = 0; index < songCount; ++index) {
    // Each song gets its own bar.  This keeps Free Bird beside Take Me Out
    // instead of placing the second song underneath the first one.
    const uint8_t bar = index;
    const int16_t center = 30;
    const bool selected = index == selectedSong_;
    const int16_t halfHeight = selected ? 7 : 2;
    CRGB color = guitarHeroMenuColors[index];
    if (!selected) {
      // Keep unselected songs visible as solid, distinct color blocks while
      // leaving a single white boundary LED above and below each block.
      color.nscale8_video(150);
      renderBarRange(context.panel, bar, center - halfHeight,
                     center + halfHeight, color);
      context.panel.setBarPixel(bar, static_cast<uint16_t>(center - halfHeight - 1),
                                CRGB::White);
      context.panel.setBarPixel(bar, static_cast<uint16_t>(center + halfHeight + 1),
                                CRGB::White);
      continue;
    }

    if (selected && menuPreviewPlaying_) {
      const uint8_t pulse = static_cast<uint8_t>(
          185U + ((context.nowMs / 12U + index * 29U) % 70U));
      color.nscale8_video(pulse);
    }
    renderBarRange(context.panel, bar, center - halfHeight,
                   center + halfHeight, color);
  }
  context.panel.showIfDirty();
}

void GuitarHeroApp::renderFailure(AppContext& context) {
  context.panel.clear();
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  if (elapsed < 250U) {
    const uint8_t scale = static_cast<uint8_t>(255U - elapsed * 80U / 250U);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      renderBarRange(context.panel, bar, 0, 59,
                     CRGB(255, 24, 20).nscale8(scale));
    }
  } else if (elapsed < 1450U) {
    const uint32_t collapse = elapsed - 250U;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const int16_t front = 59 - static_cast<int16_t>(
          min<uint32_t>(59U, (collapse + bar * 60U) * 59U / 1200U));
      renderBarRange(context.panel, bar, 0, front,
                     bar & 1U ? CRGB(255, 48, 15) : CRGB(220, 18, 12));
    }
  } else if (elapsed < failureAnimationMs) {
    const uint8_t fade = static_cast<uint8_t>(
        max<int32_t>(0, 255 - static_cast<int32_t>(
            (elapsed - 1450U) * 255U / (failureAnimationMs - 1450U))));
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      for (uint8_t ember = 0; ember < 4; ++ember) {
        const uint8_t row = static_cast<uint8_t>(2U + ember * 5U +
            ((elapsed / 90U + bar * 7U + ember * 11U) % 5U));
        context.panel.setBarPixel(bar, row,
                                   CRGB(255, 65, 10).nscale8_video(fade));
      }
    }
  }
  context.panel.showIfDirty();
}

void GuitarHeroApp::renderVictory(AppContext& context) {
  context.panel.clear();
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  const CRGB gold(255, 165, 20);
  if (elapsed < 700U) {
    const uint8_t scale = static_cast<uint8_t>(elapsed * 255U / 700U);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      renderBarRange(context.panel, bar, 4, 6, scaledColor(gold, scale));
      context.panel.setBarPixel(bar, 5, CRGB::White);
    }
  } else if (elapsed < 2400U) {
    const uint32_t phase = elapsed - 700U;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const int16_t head = 5 + static_cast<int16_t>(phase * 55U / 1700U) -
                           abs(static_cast<int16_t>(bar) - 2) * 3;
      const CRGB rocket = buttonColors[bar];
      renderBarRange(context.panel, bar, head - 5, head, rocket);
      renderBarRange(context.panel, bar, head - 1, head, CRGB::White);
    }
  } else if (elapsed < 3900U) {
    const uint32_t phase = elapsed - 2400U;
    const uint8_t pulse = static_cast<uint8_t>(150U + (phase / 80U % 2U) * 70U);
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      renderBarRange(context.panel, bar, 18, 42, scaledColor(gold, pulse));
      renderBarRange(context.panel, bar, 28, 32, CRGB::White);
      context.panel.setBarPixel(bar, 8U + ((phase / 110U + bar * 3U) % 45U),
                                buttonColors[(bar + phase / 160U) % 5U]);
    }
  } else {
    const uint8_t fade = static_cast<uint8_t>(
        max<int32_t>(0, 255 - static_cast<int32_t>(
            (elapsed - 3900U) * 255U / (victoryAnimationMs - 3900U))));
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      renderBarRange(context.panel, bar, 22, 37, scaledColor(gold, fade));
      renderBarRange(context.panel, bar, 28, 31, scaledColor(CRGB::White, fade));
    }
  }
  context.panel.showIfDirty();
}

void GuitarHeroApp::renderRating(AppContext& context) {
  context.panel.clear();
  const uint8_t stars = ratingStars();
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  const uint8_t reveal = min<uint8_t>(5, static_cast<uint8_t>(elapsed / 330U + 1U));
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const bool earned = bar < stars && bar < reveal;
    const CRGB color = earned ? CRGB(255, 170, 20) : CRGB(38, 32, 20);
    renderBarRange(context.panel, bar, 23, 37, color);
    if (earned) renderBarRange(context.panel, bar, 29, 31, CRGB::White);
  }
  context.panel.showIfDirty();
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
