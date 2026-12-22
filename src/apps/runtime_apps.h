#pragma once

#include "apps/pattern_preview/new_music_patterns.h"
#include "audio/shuffled_track_player.h"
#include "patterns/audio_level_meter_pattern.h"
#include "patterns/legacy_bar_mix_pattern.h"
#include "patterns/overlay_event_pattern.h"
#include "patterns/fireworks_event.h"
#include "patterns/interactive_events.h"
#include "patterns/thunderstorm_event.h"
#include "patterns/tetris_idle.h"
#include "patterns/guitar_hero_stage1.h"
#include "playlists/playlist_player.h"
#include "runtime/app.h"
#include "runtime/serial_stop_monitor.h"
#include "apps/simon_says/simon_says_app.h"

class AudioBandDiagnostic;

// App 2: dedicated Equalizer plus Event overlay.
class EqualizerEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;
  void handleA0DiagnosticsCommand(A0DiagnosticsCommand command);
  bool diagnosticVolumeOverrideActive() const;

 private:
  static constexpr uint32_t diagnosticSilenceMs = 5000;
  static constexpr uint32_t diagnosticVolumeStageMs = 8000;
  static constexpr uint8_t diagnosticStageSilence = 0;
  static constexpr uint8_t diagnosticStageLow = 1;
  static constexpr uint8_t diagnosticStageMedium = 2;
  static constexpr uint8_t diagnosticStageHigh = 3;
  static constexpr uint8_t diagnosticStageComplete = 4;
  static constexpr uint8_t diagnosticSilenceAttenuation = 255;
  static constexpr uint8_t diagnosticLowAttenuation = 60;
  static constexpr uint8_t diagnosticMediumAttenuation = 36;
  static constexpr uint8_t diagnosticHighAttenuation = 12;

  void updateDiagnosticTest(AppContext& context);
  void finishBandTest(AppContext& context, bool leaving = false);
  void abortDiagnosticTest();
  uint8_t diagnosticTestAttenuation() const;

  PlaylistPlayer visuals_;
  ShuffledTrackPlayer tracks_;
  OverlayEventPattern overlayEvents_;
  OverlayEventPatternSelector overlaySelector_;
  AudioLevelMeterPattern* audioMeter_ = nullptr;
  AudioBandDiagnostic* bandTest_ = nullptr;
  bool bandTestPending_ = false;
  bool diagnosticTestPending_ = false;
  bool diagnosticTestActive_ = false;
  bool diagnosticTestCompletePending_ = false;
  uint8_t diagnosticTestStage_ = diagnosticStageSilence;
  uint32_t diagnosticTestStageStartedMs_ = 0;
  uint32_t lastTrackSerial_ = 0;
};

// App 1: the complete visual pattern playlist plus Event overlay.
class PlaylistEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  static constexpr uint32_t patternDurationMs = 18000;
  static constexpr uint8_t maximumVisualWeight = 20;
  static constexpr uint8_t legacyIndex = newMusicPatternCount;
  static constexpr uint8_t equalizerIndex = legacyIndex + 1;
  static constexpr uint8_t playlistVisualCount = equalizerIndex + 1;

  void beginVisualPattern(AppContext& context, uint8_t index);
  void resetVisualSelection();
  uint8_t chooseNextVisualPattern();

  NewMusicPattern visuals_;
  LegacyBarMixPattern legacyVisual_;
  ShuffledTrackPlayer tracks_;
  OverlayEventPattern overlayEvents_;
  OverlayEventPatternSelector overlaySelector_;
  uint8_t visualPatternIndex_ = 0;
  uint8_t visualPickWeights_[playlistVisualCount] = {};
  uint32_t visualPatternStartedMs_ = 0;
  uint32_t lastTrackSerial_ = 0;
};

// App 3: silent Tetris home screen with a bounded registry of standalone
// events.
class EventOnlyApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  static constexpr uint32_t idleReturnDelayMs = 30000;
  static constexpr uint8_t eventCount = 8;
  enum class EventId : uint8_t {
    Fireworks = 0, Thunderstorm = 1, BlackHole = 2, Supernova = 3,
    Jackpot = 4, Glitch = 5, Pinball = 6, Ripple = 7, None = 255
  };
  struct EventDescriptor {
    EventId id;
    const char* name;
    const char* announcement;
    const char* soundtrack;
    int8_t volumeOffsetUnits;
    // Stateless shows return true on their final frame.
    bool (*renderTimed)(LedPanel&, uint32_t elapsedMs);
  };

  static const EventDescriptor& eventAt(uint8_t index);
  void resetEventState();
  void shuffleEvents();
  EventId nextRandomEvent();
  bool startEvent(AppContext& context, EventId id);
  bool startSelectedEvent(AppContext& context);
  bool announceSelection(AppContext& context);
  void updateActiveEvent(AppContext& context, bool eventPressed);
  void showEventFrame(AppContext& context);
  void prepareNextDrop(AudioPlayer& audio);
  void releaseEvent();
  uint8_t nextBar();
  void cancelActiveEvent(AppContext& context);
  void restoreNormalVolume(AppContext& context);
  void applyEventVolume(AppContext& context, EventId id);
  uint8_t eventIndex(EventId id) const;

  FireworksEvent fireworks_;
  ThunderstormEvent thunderstorm_;
  uint32_t timedEventStartedMs_ = 0;
  TetrisIdleScreen tetrisIdle_;
  EventId selectedEvent_ = EventId::Fireworks;
  EventId activeEvent_ = EventId::None;
  EventId lastRandomEvent_ = EventId::None;
  uint8_t shuffleOrder_[eventCount] = {};
  uint8_t shuffleIndex_ = eventCount;
  bool randomizationEnabled_ = false;
  uint32_t lastAcceptedInputMs_ = 0;
  bool idleStandby_ = false;
  struct RippleSession {
    Interactive::RippleEvent waves;
    AudioPlayer::Sample drops[LedConfig::barCount];
    uint8_t prepared = 0;
    ~RippleSession() {
      for (auto& drop : drops) drop.file.close();
    }
  };
  // Keep the sample bank ready between presses. Pinball temporarily
  // borrows the same storage for its ball and impact pools.
  union InteractiveStorage {
    Interactive::PinballEvent pinball;
    RippleSession ripple;
    InteractiveStorage() {}
    ~InteractiveStorage() {}
  } interactive_;
  uint8_t nextBar_ = 0;
};

// App 4: Guitar Hero. This is the terminal mode in the app cycle, but it still
// uses all five physical buttons as gameplay inputs. A sustained Mode + Event
// hold returns to App 1.
class GuitarHeroApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;
  void updateButtonLeds(AppContext& context);
  bool menuScreenActive() const;
  void setDevelopmentMode(bool enabled) { developmentMode_ = enabled; }

 private:
  static constexpr uint8_t gameplayButtonCount = 5;
  static constexpr uint16_t targetRowPosition = 5;
  static constexpr uint32_t targetRowDelayMs = 1000;
  static constexpr uint32_t targetLightStepMs = 75;
  static constexpr uint32_t targetRowSequenceMs = 375;
  // Calibration remains implemented for later development, but its hidden
  // entry gesture is intentionally disconnected from normal App 4 gameplay.
  static constexpr bool calibrationEntryEnabled = false;
  static constexpr uint8_t songCount = 2;
  static constexpr uint8_t maxStarPowerPhrases = 19;
  static constexpr uint32_t menuPreviewDelayMs = 350;
  static constexpr uint32_t menuPreviewTimeoutMs = 20000;
  static constexpr uint32_t failureAnimationMs = 2650;
  static constexpr uint32_t victoryAnimationMs = 5800;
  static constexpr uint32_t ratingFlourishMs = 1650;
  static constexpr uint32_t ratingHoldMs = 2000;
  static constexpr uint16_t maximumHealth = 1000;
  static constexpr uint16_t hitHealthGain = 15;
  static constexpr uint16_t starPowerHitHealthGain = 30;
  static constexpr uint16_t missHealthLoss = 40;
  static constexpr uint16_t extraPressHealthLoss = 10;
  static constexpr uint32_t calibrationCodeWindowMs = 1500;
  static constexpr uint16_t calibrationExpectedClickCount = 108;
  static constexpr uint8_t calibrationCountInClickCount = 8;
  static constexpr uint32_t calibrationFirstClickMs = 2000;
  static constexpr uint32_t calibrationClickIntervalMs = 600;
  static constexpr uint32_t calibrationExpectedDurationMs = 67000;
  static constexpr uint32_t calibrationPlaybackTimeoutMs = 75000;
  static constexpr uint32_t calibrationMatchRadiusMs = 250;
  static constexpr uint16_t calibrationMaxPresses = 512;
  static constexpr uint8_t calibrationClockResolutionUs = 4;

  enum class GameState : uint8_t {
    SongMenu,
    PreviewPlaying,
    ConfirmStartup,
    Startup,
    PreRoll,
    Playing,
    Failure,
    Victory,
    Rating,
  };

  struct SongDescriptor {
    const char* title;
    const char* artist;
    const char* fullTrack;
    const char* previewTrack;
    uint16_t fullTrackId;
    uint16_t previewTrackId;
    uint32_t durationMs;
    uint32_t lastReleaseMs;
    uint16_t chartCount;
    const GuitarHeroStage1::NoteChartEntry* chartNotes;
    uint32_t chartTimeScaleNumerator;
    uint32_t chartTimeScaleDenominator;
    uint8_t phraseCount;
  };

  struct StarPowerPhrase {
    uint16_t firstChartIndex;
    uint16_t lastChartIndex;
    uint32_t firstTimeMs;
    uint32_t lastTimeMs;
  };

  enum class CalibrationState : uint8_t {
    Inactive,
    WaitRelease,
    Playing,
    ExportMetadata,
    ExportPressHeader,
    ExportPressRows,
    ExportBeatHeader,
    ExportBeatRows,
  };

  enum class CalibrationStatus : uint8_t {
    Complete,
    StartFailed,
    PlaybackFailed,
    Timeout,
    Aborted,
  };

  struct CalibrationPress {
    int32_t rawElapsedUs = 0;
    int32_t debouncedElapsedUs = 0;
    int32_t judgeElapsedUs = 0;
    uint8_t buttonIndex = 0;
    bool rawAvailable = false;
  };

  void enterMenu(AppContext& context, bool startPreview);
  void startMenuPreview(AppContext& context);
  void updateMenu(AppContext& context);
  void beginConfirmation(AppContext& context);
  void beginStartup(AppContext& context);
  void updateStartup(AppContext& context);
  void beginSongPreRoll(AppContext& context);
  void updatePreRoll(AppContext& context);
  void updateGameplay(AppContext& context);
  void beginFailure(AppContext& context);
  void beginVictory(AppContext& context);
  void beginRating(AppContext& context);
  void updateFailure(AppContext& context);
  void updateVictory(AppContext& context);
  void updateRating(AppContext& context);
  void renderMenu(AppContext& context);
  void renderFailure(AppContext& context);
  void renderVictory(AppContext& context);
  void renderRating(AppContext& context);
  void renderBarRange(LedPanel& panel, uint8_t bar, int16_t first,
                      int16_t last, const CRGB& color);
  void resetGameplay();
  void consumeGameplayOutcomes(AppContext& context);
  void applySuccess(AppContext& context, uint16_t chartIndex);
  void applyFailure(uint16_t chartIndex);
  void applyExtraPress();
  bool updateStarPowerPhrase(uint16_t chartIndex, bool success);
  void activateStarPower(AppContext& context);
  void updateStarPowerVisual(AppContext& context);
  uint8_t ratingStars() const;
  bool startCue(AppContext& context, const char* filename);
  bool cueFinished(const AppContext& context) const;
  void stopMenuPreview(AppContext& context);
  bool allButtonsReleased(const AppContext& context) const;
  static const SongDescriptor& songAt(uint8_t index);
  static const StarPowerPhrase& phraseAt(uint8_t songIndex,
                                         uint8_t phraseIndex);
  bool updateCalibrationEntryCode(AppContext& context);
  void enterCalibration(AppContext& context);
  void updateCalibration(AppContext& context);
  void startCalibrationPlayback(AppContext& context);
  void captureCalibrationPresses(AppContext& context);
  void beginCalibrationExport(AppContext& context, CalibrationStatus status);
  void prepareCalibrationMatches();
  void exportCalibrationMetadata();
  void exportCalibrationPressHeader();
  void exportCalibrationPressRow(uint16_t index);
  void exportCalibrationBeatHeader();
  void exportCalibrationBeatRow(uint8_t clickIndex);
  void finishCalibrationExport(AppContext& context);
  void abortCalibrationForStop();
  static int8_t freshButton(const AppContext& context);
  static const __FlashStringHelper* calibrationStatusName(
      CalibrationStatus status);
  static uint32_t addSignedUs(uint32_t timestamp, int32_t offset);
  static int32_t signedUsDelta(uint32_t timestamp, uint32_t reference);
  static uint32_t addSignedMs(uint32_t timestamp, int16_t offset);
  static int32_t signedTimeDelta(uint32_t timestamp, uint32_t reference);

  GuitarHeroStage1 stage1_;
  GameState gameState_ = GameState::SongMenu;
  uint8_t selectedSong_ = 0;
  bool inputArmed_ = false;
  bool menuPreviewPlaying_ = false;
  bool menuPreviewPending_ = false;
  uint32_t menuPreviewDueMs_ = 0;
  uint32_t menuPreviewStartedMs_ = 0;
  uint32_t stateStartedMs_ = 0;
  uint32_t cueStartedMs_ = 0;
  bool cuePlaying_ = false;
  bool startupAudioPlaying_ = false;
  uint32_t startupSequenceStartedMs_ = 0;
  uint32_t preRollStartedMs_ = 0;
  uint32_t songZeroMs_ = 0;
  bool introTrackFinished_ = false;
  bool audioStartFailureReported_ = false;
  uint16_t health_ = maximumHealth;
  uint16_t resolvedNotes_ = 0;
  uint16_t successfulNotes_ = 0;
  uint16_t missedNotes_ = 0;
  uint16_t extraPresses_ = 0;
  uint32_t score_ = 0;
  uint16_t streak_ = 0;
  uint16_t maxStreak_ = 0;
  uint32_t playbackEndedMs_ = 0;
  uint8_t phraseProgress_[maxStarPowerPhrases] = {};
  bool phraseFailed_[maxStarPowerPhrases] = {};
  bool phraseSkipped_[maxStarPowerPhrases] = {};
  bool starPowerActive_ = false;
  uint32_t starPowerStartedMs_ = 0;
  int32_t starPowerStartedChartMs_ = 0;
  uint8_t activePhrase_ = 0;
  uint16_t droppedOutcomeCount_ = 0;
  bool resultsLogged_ = false;
  bool developmentMode_ = false;
  CalibrationState calibrationState_ = CalibrationState::Inactive;
  CalibrationStatus calibrationStatus_ = CalibrationStatus::Complete;
  uint8_t calibrationCodeStep_ = 0;
  uint32_t calibrationCodeDeadlineMs_ = 0;
  uint32_t calibrationSessionId_ = 0;
  uint32_t calibrationRequestUs_ = 0;
  uint32_t calibrationRequestMs_ = 0;
  uint32_t calibrationAcceptedUs_ = 0;
  uint32_t calibrationFirstFeedUs_ = 0;
  uint32_t calibrationPlaybackEndUs_ = 0;
  uint32_t calibrationUncorrectedOriginUs_ = 0;
  uint32_t calibrationNormalOriginUs_ = 0;
  uint32_t calibrationLastPollUs_ = 0;
  uint32_t calibrationMaxPollGapUs_ = 0;
  uint16_t calibrationPressCount_ = 0;
  uint16_t calibrationDroppedCount_ = 0;
  uint16_t calibrationExportPressIndex_ = 0;
  uint8_t calibrationExportBeatIndex_ = 0;
  CalibrationPress calibrationPresses_[calibrationMaxPresses] = {};
  int16_t calibrationMatchedPress_[calibrationExpectedClickCount] = {};
};
