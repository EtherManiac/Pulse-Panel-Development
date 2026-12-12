#pragma once

#include <Arduino.h>
#include <FastLED.h>

#include "controls/button_inputs.h"
#include "led/led_panel.h"

// App 4's first charted rhythm-game engine. It is deliberately isolated from
// TriggeredPulsePattern so the original standalone pulse behavior remains
// available to other applications and hardware tests.
class GuitarHeroStage1 final {
 public:
  static constexpr uint32_t travelTimeMs = 1500;
  // The original TriggeredPulsePattern used 900 ms for the full 59-row
  // top-to-bottom trip. The equivalent top-to-row-5 time is approximately
  // 900 * 54 / 59 = 824 ms. Set travelTimeMs to 824 to restore that timing.
  static constexpr int16_t inputCalibrationMs = 0;
  // Judgment-only tolerance for initial tap/sustain presses. This does not
  // alter note positions, target LEDs, or any rendered visual timing.
  static constexpr uint16_t initialHitWindowMs = 75;
  static constexpr uint8_t targetCenterRow = 5;
  static constexpr uint8_t targetSideRows = 4;
  static constexpr uint8_t targetOuterRow = 6;
  static constexpr uint8_t targetSideBrightness = 51;  // approximately 20%
  static constexpr uint16_t targetFlashMs = 120;
  static constexpr uint16_t failureDurationMs = 220;
  static constexpr uint16_t loopGapMs = 1500;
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
  static constexpr uint8_t failureDim = 32;      // approximately 12.5%

  void begin(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs);
  void update(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs);
  void stop(LedPanel& panel);

 private:
  enum class NoteState : uint8_t {
    Pending,
    Active,
    CapturedTap,
    CapturedSustain,
    ReleasedSuccess,
    Failed,
    Complete,
  };

  enum class Feedback : uint8_t {
    Normal,
    Success,
    Hold,
    ReleaseSuccess,
    Failure,
  };

  struct NoteChartEntry {
    uint32_t hitTimeMs;
    uint8_t lane;
    uint16_t holdMs;
  };

  struct NoteRuntime {
    NoteState state = NoteState::Pending;
    float captureCutOffset = 0.0f;
  };

  static constexpr uint8_t laneCount = 5;
  static constexpr uint8_t chartCount = 17;
  static const NoteChartEntry chart_[chartCount];

  void resetChart(ButtonInputs& buttons, uint32_t nowMs);
  void activateSpawnedNotes(uint32_t elapsedMs);
  void processInput(LedPanel& panel, ButtonInputs& buttons, uint32_t nowMs,
                    uint32_t elapsedMs);
  void processNoteOutcomes(LedPanel& panel, uint32_t elapsedMs,
                           uint32_t nowMs);
  void render(LedPanel& panel, uint32_t elapsedMs, uint32_t nowMs);
  void renderNote(LedPanel& panel, uint8_t index, uint32_t elapsedMs);
  void renderTargets(LedPanel& panel, uint32_t nowMs);
  void renderTargetFeedback(LedPanel& panel, uint8_t lane,
                            uint32_t nowMs);
  void serviceFailureFeedback(uint32_t nowMs);
  void setFeedback(uint8_t lane, Feedback feedback, uint32_t nowMs);
  void handlePress(LedPanel& panel, uint8_t lane, uint32_t eventElapsedMs,
                   uint32_t nowMs);
  void handleRelease(uint8_t lane, uint32_t eventElapsedMs, uint32_t nowMs);
  int8_t findEligibleNote(uint8_t lane, uint32_t eventElapsedMs) const;
  float headPosition(const NoteChartEntry& note,
                     uint32_t elapsedMs) const;
  float trailingPosition(const NoteChartEntry& note,
                         uint32_t elapsedMs) const;
  bool noteVisible(const NoteRuntime& runtime, const NoteChartEntry& note,
                   uint32_t elapsedMs) const;
  bool noteMaterialConsumed(const NoteRuntime& runtime, float headY,
                            float row) const;
  bool noteFinished(const NoteRuntime& runtime, const NoteChartEntry& note,
                    uint32_t elapsedMs) const;
  void markFailed(uint8_t index, uint32_t elapsedMs, uint32_t nowMs,
                  bool retainCaptureCut);
  void drawBodyPixel(LedPanel& panel, uint8_t lane, uint16_t row,
                     const CRGB& color);
  void drawTargetPixel(LedPanel& panel, uint8_t lane, uint8_t row,
                       const CRGB& color);
  static CRGB laneColor(uint8_t lane);
  static CRGB markerColor(uint8_t lane);
  static CRGB scaledColor(const CRGB& color, uint8_t scale);
  static uint8_t nearestRow(float position);
  static bool inTargetWindow(float position);

  NoteRuntime notes_[chartCount] = {};
  int8_t heldSustainNote_[laneCount] = {-1, -1, -1, -1, -1};
  bool pressLocked_[laneCount] = {};
  Feedback feedback_[laneCount] = {};
  uint32_t feedbackStartedMs_[laneCount] = {};
  uint32_t feedbackUntilMs_[laneCount] = {};
  uint8_t pendingFailureMask_ = 0;
  uint32_t chartEpochMs_ = 0;
  uint32_t loopGapStartedMs_ = 0;
  bool waitingForLoop_ = false;
};
