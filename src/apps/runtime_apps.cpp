#include "apps/runtime_apps.h"
#include "apps/full_system/gh_sync.h"
#include "apps/audio_band_diagnostic.h"

#include <Arduino.h>
#include <new>

#include "config/audio_config.h"
#include "config/led_config.h"
#include "config/pin_config.h"
#include "playlists/audio_meter_playlist.h"
#include "patterns/arcade_events.h"
#include "patterns/cosmic_events.h"
#include "patterns/everlong_easy_5lane_chart.h"
#include "patterns/free_bird_easy_5lane_chart.h"
#include "patterns/killer_queen_easy_5lane_chart.h"
#include "patterns/launch_disco_events.h"
#include "patterns/misery_business_easy_5lane_chart.h"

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
    CRGB(0, 230, 80),    // Everlong
    CRGB(255, 0, 135),   // Misery Business
    CRGB(255, 220, 0),   // Killer Queen
};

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

void PlaylistEventApp::toggleVisualSet(AppContext& context) {
  if (!untestedPatternCount) {
    Serial.println(F("No untested visuals. Normal rotation continues."));
    return;
  }
  untestedVisuals_ = !untestedVisuals_;
  audioMeterPattern().finishBlendLog();
  if (untestedVisuals_) {
    Serial.print(F("Untested: 1-"));
    Serial.print(untestedPatternCount);
    Serial.println(F(" + Enter selects, u exits. Music buttons unchanged."));
    selectUntested(context, 1);
  } else {
    Serial.println(F("Playlist visuals: Normal"));
    beginVisualPattern(context, chooseNextVisualPattern());
  }
}

void PlaylistEventApp::selectUntested(AppContext& context, uint8_t number) {
  if (!untestedVisuals_) return;
  if (!number || number > untestedPatternCount) {
    Serial.println(F("No visual with that number."));
    return;
  }
  const auto id = static_cast<NewMusicPatternId>(firstUntestedPattern + number - 1);
  visuals_.setPattern(id);
  visuals_.begin(context.panel, {context.nowMs, context.audioState, context.controlState});
  Serial.print(F("Untested "));
  Serial.print(number);
  Serial.print(F(" - "));
  Serial.println(newMusicPatternName(id));
}

uint8_t PlaylistEventApp::chooseNextVisualPattern() {
  uint16_t totalWeight = 0;
  for (uint8_t index = 0; index < playlistVisualCount; ++index) {
    if (index != visualPatternIndex_) totalWeight += visualPickWeights_[index];
  }

  if (totalWeight == 0) return visualPatternIndex_;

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
  if (visualPatternIndex_ < legacyIndex) {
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
  untestedVisuals_ = false;
  resetVisualSelection();
  if (firstEntry_) {
    // Treat EQ as the previous draw only at boot. App 1 should look
    // distinct from App 2 until the first normal background rotation.
    visualPatternIndex_ = equalizerIndex;
    firstEntry_ = false;
  }
  if (untestedPatternCount) {
    Serial.println(F("Playlist visuals: Normal. Press u to toggle Untested."));
  }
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
    if (!untestedVisuals_ && visualPatternIndex_ == equalizerIndex) {
      meter.selectNewTrackPalette();
    }
  }
  const VisualContext visualContext{context.nowMs, context.audioState,
                                    context.controlState};
  // Keep the blend and beat grid warm without touching the other visuals' pixels.
  meter.analyze(visualContext);
  if (!untestedVisuals_ &&
      context.nowMs - visualPatternStartedMs_ >= patternDurationMs) {
    meter.finishBlendLog();
    beginVisualPattern(context, chooseNextVisualPattern());
  }
  if (untestedVisuals_ || visualPatternIndex_ < legacyIndex) {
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
      {EventId::RocketLaunch, "Rocket Launch", AudioConfig::rocketLaunchAnnouncementCue,
       AudioConfig::rocketLaunchEventTrack, 0, LaunchDiscoEvents::rocketLaunch},
      {EventId::DiscoParty, "Disco Party", AudioConfig::discoPartyAnnouncementCue,
       AudioConfig::discoPartyEventTrack, 0, LaunchDiscoEvents::discoParty},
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
       TakeMeOutEasy5Lane::kNotes, 6},
      {"Free Bird", "Lynyrd Skynyrd", AudioConfig::guitarHeroFreeBirdTrack,
       AudioConfig::guitarHeroFreeBirdPreviewTrack, 8701, 8601,
       FreeBirdEasy5Lane::kAudioDurationMs,
       FreeBirdEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(FreeBirdEasy5Lane::kNoteCount),
       FreeBirdEasy5Lane::kNotes,
       static_cast<uint8_t>(FreeBirdEasy5Lane::kPhraseCount)},
      {"Everlong", "Foo Fighters", AudioConfig::guitarHeroEverlongTrack,
       AudioConfig::guitarHeroEverlongPreviewTrack, 8702, 8602,
       EverlongEasy5Lane::kAudioDurationMs, EverlongEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(EverlongEasy5Lane::kNoteCount),
       EverlongEasy5Lane::kNotes, EverlongEasy5Lane::kPhraseCount,
       {GuitarHeroTiming::scaleDenominator, GuitarHeroTiming::everlongDelayMs}},
      {"Misery Business", "Paramore", AudioConfig::guitarHeroMiseryBusinessTrack,
       AudioConfig::guitarHeroMiseryBusinessPreviewTrack, 8703, 8603,
       MiseryBusinessEasy5Lane::kAudioDurationMs,
       MiseryBusinessEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(MiseryBusinessEasy5Lane::kNoteCount),
       MiseryBusinessEasy5Lane::kNotes, MiseryBusinessEasy5Lane::kPhraseCount},
      {"Killer Queen", "Queen", AudioConfig::guitarHeroKillerQueenTrack,
       AudioConfig::guitarHeroKillerQueenPreviewTrack, 8704, 8604,
       KillerQueenEasy5Lane::kAudioDurationMs,
       KillerQueenEasy5Lane::kLastReleaseMs,
       static_cast<uint16_t>(KillerQueenEasy5Lane::kNoteCount),
       KillerQueenEasy5Lane::kNotes, KillerQueenEasy5Lane::kPhraseCount},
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
  // Everlong_StarPower_Remapped.csv uses inclusive note indices. A hold
  // can extend past the marker end, so retain the supplied marker times.
  static const StarPowerPhrase everlongPhrases[] = {
      {40, 52, 16665, 21492},
      {94, 105, 37922, 42385},
      {151, 159, 60515, 63645},
      {221, 226, 89745, 92952},
      {277, 288, 113855, 118603},
      {335, 342, 136823, 139770},
      {387, 392, 159610, 162828},
      {438, 445, 180674, 183938},
      {486, 496, 200416, 205178},
      {537, 544, 223208, 226613},
  };
  static_assert(sizeof(everlongPhrases) / sizeof(everlongPhrases[0]) ==
                    EverlongEasy5Lane::kPhraseCount,
                "Check Everlong Star Power phrase count");
  // MiseryBusiness_StarPower.csv indexes button rows, including both
  // members of each chord. Marker end times are exclusive.
  static const StarPowerPhrase miseryBusinessPhrases[] = {
      {8, 11, 6582, 8879},
      {25, 28, 18197, 20494},
      {48, 52, 34323, 37401},
      {80, 84, 53745, 56563},
      {108, 112, 73168, 75986},
      {138, 142, 92589, 95667},
      {166, 167, 110624, 111360},
      {185, 188, 131432, 134250},
      {216, 220, 153630, 156360},
      {252, 253, 180682, 181418},
  };
  static_assert(sizeof(miseryBusinessPhrases) / sizeof(miseryBusinessPhrases[0]) ==
                    MiseryBusinessEasy5Lane::kPhraseCount,
                "Check Misery Business Star Power phrase count");
  // KillerQueen_StarPower.csv uses inclusive indices and exclusive end times.
  static const StarPowerPhrase killerQueenPhrases[] = {
      {31, 39, 21326, 25561},
      {88, 92, 59156, 61193},
      {136, 145, 84940, 89789},
      {195, 200, 117406, 121714},
      {237, 242, 141970, 145228},
      {262, 268, 160516, 166672},
  };
  static_assert(sizeof(killerQueenPhrases) / sizeof(killerQueenPhrases[0]) ==
                    KillerQueenEasy5Lane::kPhraseCount,
                "Check Killer Queen Star Power phrase count");
  if (songIndex == 4) {
    return killerQueenPhrases[phraseIndex < KillerQueenEasy5Lane::kPhraseCount
                                  ? phraseIndex : 0];
  }
  if (songIndex == 3) {
    return miseryBusinessPhrases[phraseIndex < MiseryBusinessEasy5Lane::kPhraseCount
                                     ? phraseIndex : 0];
  }
  if (songIndex == 2) {
    return everlongPhrases[phraseIndex < EverlongEasy5Lane::kPhraseCount
                               ? phraseIndex : 0];
  }
  if (songIndex == 1) {
    return freeBirdPhrases[phraseIndex < 19 ? phraseIndex : 0];
  }
  return takeMeOutPhrases[phraseIndex < 6 ? phraseIndex : 0];
}

void GuitarHeroApp::handleGhSync(AppContext& context, GhSyncCommand command,
                                 bool inGame) {
  if (ghSync.active()) {
    if (command.action == GhSyncCommand::Stop) {
      ghSync.finish("STOP");
      enterMenu(context, false);
    } else {
      ghSync.reject("ALREADY_RUNNING");
    }
    return;
  }
  if (ghSync.pending()) {
    ghSync.reject("DRAINING");
    return;
  }
  if (command.action == GhSyncCommand::List) {
    for (uint8_t i = 0; i < songCount; ++i) {
      const auto& song = songAt(i);
      Serial.print(F("GH_SYNC_SONG,"));
      Serial.print(i + 1);
      Serial.print(',');
      Serial.print(song.fullTrackId);
      Serial.print(',');
      Serial.print(song.title);
      Serial.print(',');
      Serial.println(song.artist);
    }
  } else if (command.action == GhSyncCommand::Stop) {
    Serial.println(F("GH_SYNC_REJECT,0,NOT_RUNNING"));
  } else if (command.action != GhSyncCommand::Start || !command.song ||
             command.song > songCount) {
    Serial.println(F("GH_SYNC_REJECT,0,USE_GH_SYNC_LIST"));
  } else if (!inGame || !menuScreenActive()) {
    Serial.println(F("GH_SYNC_REJECT,0,APP4_MENU_REQUIRED"));
  } else {
    const auto& song = songAt(command.song - 1);
    if (!ghSync.begin(song.fullTrackId, song.timing)) return;
    selectedSong_ = command.song - 1;
    beginConfirmation(context);
  }
}

void GuitarHeroApp::begin(AppContext& context) {
  // Normal gameplay leaves the feedback pins alone. Only GH_SYNC starts the ADC.
  randomSeed(micros());
  context.audio.stop();
  context.panel.clear();
  selectedSong_ = 0;
  resetGameplay();
  enterMenu(context, true);
  Serial.println(F("Guitar Hero app started; song menu ready."));
}

void GuitarHeroApp::update(AppContext& context) {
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
  ghSync.finish("APP_EXIT");
  context.audio.stop();
  stage1_.stop(context.panel);
  stopCommon(context);
}

void GuitarHeroApp::updateButtonLeds(AppContext& context) {
  if (gameState_ == GameState::Failure || gameState_ == GameState::Victory ||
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
  if (!ghSync.active()) Serial.println(F("Guitar Hero song confirmed; confirmation cue started."));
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
  if (!ghSync.active()) Serial.println(F("Guitar Hero startup cue and target reveal started."));
}

void GuitarHeroApp::updateStartup(AppContext& context) {
  if (startupAudioPlaying_ && !context.audio.isPlaying()) {
    startupAudioPlaying_ = false;
    introTrackFinished_ = true;
    if (!ghSync.active()) Serial.println(F("Guitar Hero startup track complete"));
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
  songZeroMs_ = context.nowMs + GuitarHeroStage1::preRollMs +
                song.timing.effectiveOriginOffsetMs();
  audioStartFailureReported_ = false;
  gameState_ = GameState::PreRoll;
  stateStartedMs_ = context.nowMs;
  stage1_.setStarPowerVisual(false, 0, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  const GuitarHeroStage1::ChartDefinition chart = {
      song.chartNotes, song.chartCount, song.lastReleaseMs, song.timing};
  stage1_.begin(context.panel, context.buttons, context.nowMs, songZeroMs_,
                chart);
  if (ghSync.active()) {
    ghSync.preRoll(context.nowMs);
    return;
  }
  Serial.print(F("Guitar Hero "));
  Serial.print(song.title);
  Serial.println(F(" visual pre-roll started."));
}

void GuitarHeroApp::updatePreRoll(AppContext& context) {
  const SongDescriptor& song = songAt(selectedSong_);
  stage1_.setStarPowerVisual(false, 0, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  // Clamp the last pre-roll frame to the handoff. Rendering twice here
  // used to consume part of the sync delay and could rewind the chart.
  const uint32_t elapsed = context.nowMs - preRollStartedMs_;
  const uint32_t frameMs = preRollStartedMs_ +
                           min(elapsed, GuitarHeroStage1::preRollMs);
  stage1_.update(context.panel, context.buttons, context.nowMs,
                 stage1_.chartTimeAt(frameMs));
  if (elapsed < GuitarHeroStage1::preRollMs) return;

  // Anchor once, after rendering and before the decoder's blocking prefill.
  if (ghSync.active()) ghSync.beforePlay();
  const uint32_t commandMs = millis();
  const bool accepted = context.audio.play(song.fullTrack);
  songZeroMs_ = commandMs + song.timing.effectiveOriginOffsetMs();
  stage1_.setChartZeroMs(songZeroMs_);
  if (ghSync.active()) {
    ghSync.afterPlay(accepted, context.audio.isPlaying(), songZeroMs_);
  }
  if (!accepted) {
    if (ghSync.active()) {
      ghSync.finish("PLAY_FAILED");
      enterMenu(context, false);
      return;
    }
    Serial.println(F("Guitar Hero full-song playback failed; returning to menu."));
    enterMenu(context, true);
    return;
  }
  gameState_ = GameState::Playing;
  stateStartedMs_ = context.nowMs;
  if (ghSync.active()) return;
  Serial.print(F("Guitar Hero playback started: song="));
  Serial.print(song.title);
  Serial.print(F(", full_track_id="));
  Serial.print(song.fullTrackId);
  Serial.print(F(", chart_count="));
  Serial.print(song.chartCount);
  Serial.print(F(", timing_request_ms="));
  Serial.print(commandMs);
  Serial.print(F(", chart_origin_ms="));
  Serial.print(songZeroMs_);
  Serial.print(F(", audio_offset_ms="));
  Serial.print(GuitarHeroTiming::audioStartLatencyMs);
  Serial.print(F(", system_sync_offset_ms="));
  Serial.print(GuitarHeroTiming::globalSyncOffsetMs);
  Serial.print(F(", effective_chart_origin_offset_ms="));
  Serial.print(song.timing.effectiveOriginOffsetMs());
  Serial.print(F(", global_scale="));
  Serial.print(GuitarHeroTiming::globalScaleNumerator);
  Serial.print(F("/"));
  Serial.print(GuitarHeroTiming::scaleDenominator);
  Serial.print(F(", song_scale="));
  Serial.print(song.timing.songScaleNumerator);
  Serial.print(F("/"));
  Serial.println(GuitarHeroTiming::scaleDenominator);
}

void GuitarHeroApp::updateGameplay(AppContext& context) {
  const int32_t chartTime = stage1_.chartTimeAt(context.nowMs);
  if (ghSync.recording()) {
    ghSync.update(chartTime, stage1_.nextChartIndex(),
                  context.audioState.appliedAttenuation, context.audio.isPlaying());
  }
  updateStarPowerVisual(context, chartTime);
  stage1_.update(context.panel, context.buttons, context.nowMs, chartTime);
  consumeGameplayOutcomes(context);
  if (ghSync.recording()) {
    // Keep running the real note engine through the entire MP3 tail.
    // The user's development/no-fail setting is never changed.
    if (!context.audio.isPlaying()) {
      ghSync.finish(stage1_.isComplete() ? "EOF" : "EOF_BEFORE_CHART_END");
      enterMenu(context, false);
    }
    return;
  }
  if (health_ == 0 && !developmentMode_) {
    beginFailure(context);
    return;
  }

  if (!context.audio.isPlaying()) {
    playbackEndedMs_ = context.nowMs;
    if (stage1_.isComplete() &&
        chartTime >= static_cast<int32_t>(stage1_.lastReleaseMs())) {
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
  if (!cuePlaying_ && !ghSync.active()) {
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

    const uint16_t expected = static_cast<uint16_t>(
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
  starPowerStartedChartMs_ = stage1_.chartTimeAt(context.nowMs);
  activePhrase_ = 0;
  stage1_.setStarPowerVisual(true, 255, context.nowMs);
  stage1_.setStarPowerPhrase(0, 0, false);
  if (ghSync.active()) return;
  Serial.print(F("Guitar Hero Star Power activated at chart_ms="));
  Serial.println(starPowerStartedChartMs_);
}

void GuitarHeroApp::updateStarPowerVisual(AppContext& context, int32_t chartTime) {
  if (starPowerActive_) {
    const int32_t elapsed = chartTime - starPowerStartedChartMs_;
    if (elapsed >= 10000) {
      starPowerActive_ = false;
      stage1_.setStarPowerVisual(false, 0, context.nowMs);
      if (!ghSync.active()) Serial.println(F("Guitar Hero Star Power expired."));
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
    const int32_t leadIn = static_cast<int32_t>(phrase.firstTimeMs) -
                           static_cast<int32_t>(GuitarHeroStage1::travelTimeMs);
    if (!phraseFailed_[index] && !phraseSkipped_[index] &&
        chartTime >= leadIn &&
        chartTime <= static_cast<int32_t>(phrase.lastTimeMs + 700U)) {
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
