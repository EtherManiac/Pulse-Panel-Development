#pragma once

#include <Arduino.h>
#include <FastLED.h>

#include "controls/button_inputs.h"
#include "led/led_panel.h"
#include "patterns/take_me_out_easy_5lane_chart.h"

// App 4's chart engine. The class name is retained so the existing App 4
// wiring and visual implementation remain unchanged while the active score
// uses the supplied Easy five-lane adaptation.
class GuitarHeroStage1 final {
 public:
  using NoteChartEntry = GuitarHeroChartNote;

  enum class OutcomeType : uint8_t { Success, Failure, ExtraPress };

  struct Outcome {
    OutcomeType type = OutcomeType::Failure;
    uint16_t chartIndex = 0;
  };

  static constexpr uint32_t travelTimeMs = 1500;
  static constexpr int16_t inputCalibrationMs = 0;
  // Existing audio-start offset is retained separately from the reversible
  // system synchronization trial. Positive values move the complete chart
  // timeline later relative to the unchanged audio request.
  static constexpr int16_t audioStartLatencyMs = 0;
  static constexpr int16_t systemSyncOffsetMs = 100;
  static constexpr int16_t chartOriginOffsetMs =
      audioStartLatencyMs + systemSyncOffsetMs;
  // Take Me Out's per-song visual timing experiment. This is not a multiplier
  // on the device clock or the audio stream. Set the bool false for a 1.0 A/B
  // build. Other songs provide their own scale explicitly.
  static constexpr bool useExperimentalChartTimeScale = true;
  static constexpr uint32_t chartTimeScaleDenominator = 10000;
  static constexpr uint32_t experimentalChartTimeScaleNumerator = 9982;
  static constexpr uint32_t takeMeOutChartTimeScaleNumerator =
      useExperimentalChartTimeScale ? experimentalChartTimeScaleNumerator
                                    : chartTimeScaleDenominator;
  static constexpr uint32_t preRollMs = travelTimeMs;
  static constexpr uint8_t maxActiveNotes = 32;

  struct ChartDefinition {
    const NoteChartEntry* notes = nullptr;
    uint16_t noteCount = 0;
    uint32_t lastReleaseMs = 0;
    uint32_t timeScaleNumerator = chartTimeScaleDenominator;
    uint32_t timeScaleDenominator = chartTimeScaleDenominator;
  };

  // Judgment-only tolerance for initial tap/sustain presses. This does not
  // alter note positions, target LEDs, or rendered visual timing.
  // Judgment-only tolerance. Visual note positions and target geometry are
  // unchanged; this widens accepted initial tap/sustain presses to +/-125 ms.
  static constexpr uint16_t initialHitWindowMs = 125;
  // Sustain releases get twice the initial timing tolerance. This affects only
  // release judgment and the late-release failure deadline, not visuals.
  static constexpr uint16_t releaseWindowMs = initialHitWindowMs * 2U;
  static constexpr uint8_t targetCenterRow = 5;
  static constexpr uint8_t targetSideRows = 4;
  static constexpr uint8_t targetOuterRow = 6;
  static constexpr uint8_t targetSideBrightness = 51;  // approximately 20%
  static constexpr uint16_t targetFlashMs = 120;
  static constexpr uint16_t failureDurationMs = 220;

  // Option B is the delivered style. Set enableSustainBands to true for the
  // earlier Option C-style periodic body bands.
  static constexpr bool enableSustainBands = false;
  static constexpr bool enablePressMarker = true;
  static constexpr bool enableReleaseMarker = true;
  static constexpr uint8_t bandInterval = 6;
  static constexpr uint8_t bandBrightness = 77;  // approximately 30%
  static constexpr uint8_t markerWhiteMix = 96;
  static constexpr uint8_t whiteSustainBodyBrightness = 64;
  static constexpr uint8_t tapBodyLength = 3;
  static constexpr uint8_t trailLength = 3;
  static constexpr uint8_t failureDim = 32;  // approximately 12.5%

  void begin(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs,
             uint32_t chartZeroMs, const ChartDefinition& chart);
  void update(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs,
              int32_t chartTimeMs);
  void stop(LedPanel& panel);
  void setChartZeroMs(uint32_t chartZeroMs) { chartZeroMs_ = chartZeroMs; }
  void setStarPowerVisual(bool active, uint8_t colorScale,
                          uint32_t activationMs);
  void setStarPowerPhrase(uint16_t firstIndex, uint16_t lastIndex,
                          bool enabled);
  uint8_t consumeOutcomes(Outcome* output, uint8_t capacity);
  uint16_t droppedOutcomeCount() const { return droppedOutcomeCount_; }
  void renderIdle(LedPanel& panel);
  bool isComplete() const { return chartComplete_; }
  uint16_t chartCount() const { return chart_.noteCount; }
  uint32_t effectiveLastReleaseMs() const {
    return scaleChartTimeMs(chart_.lastReleaseMs,
                            chart_.timeScaleNumerator,
                            chart_.timeScaleDenominator);
  }
  uint32_t chartTimeScaleNumerator() const {
    return chart_.timeScaleNumerator;
  }
  uint32_t activeChartTimeScaleDenominator() const {
    return chart_.timeScaleDenominator;
  }
  static uint32_t scaleChartTimeMs(uint32_t rawTimeMs, uint32_t numerator,
                                   uint32_t denominator);

 private:
  enum class NoteState : uint8_t {
    Active,
    CapturedTap,
    CapturedSustain,
    ReleasedSuccess,
    Failed,
  };

  enum class Feedback : uint8_t {
    Normal,
    Success,
    Hold,
    ReleaseSuccess,
    Failure,
  };

  struct NoteRuntime {
    bool used = false;
    uint16_t chartIndex = 0;
    NoteState state = NoteState::Active;
    float captureCutOffset = 0.0f;
  };

  static constexpr uint8_t laneCount = 5;

  const NoteChartEntry& chartAt(uint16_t index) const;
  uint32_t effectiveHitTimeMs(const NoteChartEntry& note) const;
  uint32_t effectiveReleaseTimeMs(const NoteChartEntry& note) const;
  void resetChart(ButtonInputs& buttons, uint32_t nowMs);
  void activateSpawnedNotes(int32_t chartTimeMs);
  void processInput(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs,
                    int32_t chartTimeMs);
  void processNoteOutcomes(LedPanel& panel, int32_t chartTimeMs,
                           uint32_t nowMs);
  void render(LedPanel& panel, int32_t chartTimeMs, uint32_t nowMs);
  void renderNote(LedPanel& panel, uint8_t slot, int32_t chartTimeMs);
  void renderTargets(LedPanel& panel, uint32_t nowMs);
  void renderTargetFeedback(LedPanel& panel, uint8_t lane,
                            uint32_t nowMs);
  void serviceFailureFeedback(uint32_t nowMs);
  void setFeedback(uint8_t lane, Feedback feedback, uint32_t nowMs);
  void handlePress(LedPanel& panel, uint8_t lane, int32_t chartTimeMs,
                   uint32_t nowMs);
  void handleRelease(uint8_t lane, int32_t chartTimeMs, uint32_t nowMs);
  int8_t findEligibleNote(uint8_t lane, int32_t chartTimeMs) const;
  float headPosition(const NoteChartEntry& note, int32_t chartTimeMs) const;
  float trailingPosition(const NoteChartEntry& note,
                         int32_t chartTimeMs) const;
  bool noteVisible(const NoteRuntime& runtime, const NoteChartEntry& note,
                   int32_t chartTimeMs) const;
  bool noteMaterialConsumed(const NoteRuntime& runtime, float headY,
                            float row) const;
  bool noteFinished(const NoteRuntime& runtime, const NoteChartEntry& note,
                    int32_t chartTimeMs) const;
  void markFailed(uint8_t slot, int32_t chartTimeMs, uint32_t nowMs,
                  bool retainCaptureCut);
  int8_t allocateNoteSlot(uint16_t chartIndex);
  void releaseNoteSlot(uint8_t slot);
  void updateChartCompletion(int32_t chartTimeMs);
  void queueOutcome(OutcomeType type, uint16_t chartIndex);
  bool hasAttributableNote(uint8_t lane, int32_t chartTimeMs) const;
  void renderPowerSweep(LedPanel& panel, uint32_t nowMs);
  void drawBodyPixel(LedPanel& panel, uint8_t lane, uint16_t row,
                     const CRGB& color);
  void drawTargetPixel(LedPanel& panel, uint8_t lane, uint8_t row,
                       const CRGB& color);
  static CRGB laneColor(uint8_t lane);
  static CRGB markerColor(uint8_t lane);
  static CRGB scaledColor(const CRGB& color, uint8_t scale);
  static uint8_t nearestRow(float position);
  static bool inTargetWindow(float position);
  static int32_t signedTimeDelta(uint32_t timestamp, uint32_t reference);

  NoteRuntime notes_[maxActiveNotes] = {};
  ChartDefinition chart_ = {};
  int8_t heldSustainNote_[laneCount] = {-1, -1, -1, -1, -1};
  bool pressLocked_[laneCount] = {};
  Feedback feedback_[laneCount] = {};
  uint32_t feedbackStartedMs_[laneCount] = {};
  uint32_t feedbackUntilMs_[laneCount] = {};
  uint8_t pendingFailureMask_ = 0;
  uint16_t nextChartIndex_ = 0;
  uint8_t activeSlotCount_ = 0;
  uint32_t chartZeroMs_ = 0;
  bool chartComplete_ = false;
  bool capacityFaultReported_ = false;
  static constexpr uint8_t outcomeQueueCapacity = 16;
  Outcome outcomeQueue_[outcomeQueueCapacity] = {};
  uint8_t outcomeCount_ = 0;
  uint16_t droppedOutcomeCount_ = 0;
  bool starPowerActive_ = false;
  uint8_t starPowerColorScale_ = 0;
  uint32_t starPowerActivationMs_ = 0;
  bool starPowerPhraseEnabled_ = false;
  uint16_t starPowerPhraseFirst_ = 0;
  uint16_t starPowerPhraseLast_ = 0;
};
