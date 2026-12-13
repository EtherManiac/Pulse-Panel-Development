#include "patterns/guitar_hero_stage1.h"

#include <math.h>

#include "config/led_config.h"

namespace {
constexpr CRGB kLaneColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

constexpr CRGB kSuccessCenter(255, 245, 220);
constexpr CRGB kSuccessSide(255, 35, 0);
constexpr CRGB kFailure(255, 0, 0);
constexpr CRGB kStarPowerNote(40, 220, 255);
constexpr CRGB kStarPowerHighlight(200, 245, 255);
constexpr CRGB kStarPowerPhrase(255, 25, 210);
constexpr CRGB kStarPowerPhraseHighlight(255, 200, 245);

static_assert(TakeMeOutEasy5Lane::kNoteCount == 490,
              "Take Me Out Easy five-lane chart count changed");
}  // namespace

const GuitarHeroStage1::NoteChartEntry& GuitarHeroStage1::chartAt(
    uint16_t index) const {
  return chart_.notes[index];
}

uint32_t GuitarHeroStage1::scaleChartTimeMs(uint32_t rawTimeMs,
                                            uint32_t numerator,
                                            uint32_t denominator) {
  if (denominator == 0) return rawTimeMs;
  return static_cast<uint32_t>(
      (static_cast<uint64_t>(rawTimeMs) * numerator + denominator / 2U) /
      denominator);
}

uint32_t GuitarHeroStage1::effectiveHitTimeMs(
    const NoteChartEntry& note) const {
  return scaleChartTimeMs(note.hitTimeMs, chart_.timeScaleNumerator,
                          chart_.timeScaleDenominator);
}

uint32_t GuitarHeroStage1::effectiveReleaseTimeMs(
    const NoteChartEntry& note) const {
  // Scale the raw endpoint, rather than scaling a rounded duration. This
  // keeps onset and release on one mapping and avoids accumulated rounding.
  return scaleChartTimeMs(note.hitTimeMs + note.holdMs,
                          chart_.timeScaleNumerator,
                          chart_.timeScaleDenominator);
}

void GuitarHeroStage1::begin(LedPanel& panel, ButtonInputs& buttons,
                             uint32_t nowMs, uint32_t chartZeroMs,
                             const ChartDefinition& chart) {
  chart_ = chart;
  chartZeroMs_ = chartZeroMs;
  resetChart(buttons, nowMs);
  render(panel, signedTimeDelta(nowMs, chartZeroMs_), nowMs);
  panel.showIfDirty();
}

void GuitarHeroStage1::stop(LedPanel& panel) {
  panel.clear();
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    notes_[slot].used = false;
  }
  activeSlotCount_ = 0;
}

void GuitarHeroStage1::renderIdle(LedPanel& panel) {
  panel.clear();
  renderTargets(panel, 0);
  panel.showIfDirty();
}

void GuitarHeroStage1::resetChart(ButtonInputs& buttons, uint32_t nowMs) {
  nextChartIndex_ = 0;
  activeSlotCount_ = 0;
  chartComplete_ = false;
  capacityFaultReported_ = false;
  pendingFailureMask_ = 0;
  outcomeCount_ = 0;
  droppedOutcomeCount_ = 0;
  starPowerActive_ = false;
  starPowerColorScale_ = 0;
  starPowerActivationMs_ = 0;
  starPowerPhraseEnabled_ = false;
  starPowerPhraseFirst_ = 0;
  starPowerPhraseLast_ = 0;
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    notes_[slot] = NoteRuntime{};
  }
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    heldSustainNote_[lane] = -1;
    pressLocked_[lane] = buttons.pressed(static_cast<ControlButton>(lane));
    feedback_[lane] = Feedback::Normal;
    feedbackStartedMs_[lane] = nowMs;
    feedbackUntilMs_[lane] = nowMs;
  }
}

void GuitarHeroStage1::update(LedPanel& panel, ButtonInputs& buttons,
                              uint32_t nowMs, int32_t chartTimeMs) {
  if (!chartComplete_) {
    activateSpawnedNotes(chartTimeMs);
    processInput(panel, buttons, nowMs, chartTimeMs);
    processNoteOutcomes(panel, chartTimeMs, nowMs);
    serviceFailureFeedback(nowMs);
  }
  render(panel, chartTimeMs, nowMs);
  panel.showIfDirty();
  updateChartCompletion(chartTimeMs);
}

void GuitarHeroStage1::activateSpawnedNotes(int32_t chartTimeMs) {
  while (nextChartIndex_ < chart_.noteCount) {
    const NoteChartEntry& note = chartAt(nextChartIndex_);
    if (chartTimeMs + static_cast<int32_t>(travelTimeMs) <
        static_cast<int32_t>(effectiveHitTimeMs(note))) {
      break;
    }

    const int8_t slot = allocateNoteSlot(nextChartIndex_);
    if (slot < 0) {
      if (!capacityFaultReported_) {
        capacityFaultReported_ = true;
        Serial.println(F("Guitar Hero chart capacity fault; chart paused"));
      }
      return;
    }
    ++nextChartIndex_;
  }
}

void GuitarHeroStage1::processInput(LedPanel& panel, ButtonInputs& buttons,
                                    uint32_t nowMs, int32_t) {
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    const ControlButton button = static_cast<ControlButton>(lane);
    if (!buttons.changed(button)) continue;
    const int32_t eventChartTime =
        signedTimeDelta(buttons.changedAt(button), chartZeroMs_) +
        inputCalibrationMs;

    if (buttons.pressed(button)) {
      if (!pressLocked_[lane]) {
        pressLocked_[lane] = true;
        handlePress(panel, lane, eventChartTime, nowMs);
      }
    } else {
      pressLocked_[lane] = false;
      handleRelease(lane, eventChartTime, nowMs);
    }
  }
}

void GuitarHeroStage1::handlePress(LedPanel&, uint8_t lane,
                                    int32_t chartTimeMs, uint32_t nowMs) {
  if (heldSustainNote_[lane] >= 0) return;
  const int8_t slot = findEligibleNote(lane, chartTimeMs);
  if (slot < 0) {
    // Do not double-penalize a press that is plausibly an early/late attempt
    // on an active note; that note will receive its normal terminal outcome.
    if (!hasAttributableNote(lane, chartTimeMs)) {
      queueOutcome(OutcomeType::ExtraPress, 0xFFFF);
    }
    return;
  }

  NoteRuntime& runtime = notes_[slot];
  const NoteChartEntry& note = chartAt(runtime.chartIndex);
  if (note.holdMs == 0) {
    runtime.state = NoteState::CapturedTap;
    runtime.captureCutOffset = max(
        0.0f, 6.5f - headPosition(note, chartTimeMs));
    setFeedback(lane, Feedback::Success, nowMs);
    queueOutcome(OutcomeType::Success, runtime.chartIndex);
    return;
  }

  runtime.state = NoteState::CapturedSustain;
  runtime.captureCutOffset = max(
      0.0f, 6.5f - headPosition(note, chartTimeMs));
    heldSustainNote_[lane] = slot;
    setFeedback(lane, Feedback::Success, nowMs);
}

void GuitarHeroStage1::handleRelease(uint8_t lane, int32_t chartTimeMs,
                                     uint32_t nowMs) {
  const int8_t slot = heldSustainNote_[lane];
  heldSustainNote_[lane] = -1;
  if (slot < 0 || slot >= maxActiveNotes || !notes_[slot].used) return;

  NoteRuntime& runtime = notes_[slot];
  if (runtime.state != NoteState::CapturedSustain) return;

  const NoteChartEntry& note = chartAt(runtime.chartIndex);
  const int32_t releaseError =
      chartTimeMs - static_cast<int32_t>(effectiveReleaseTimeMs(note));
  if (releaseError >= -static_cast<int32_t>(releaseWindowMs) &&
      releaseError <= static_cast<int32_t>(releaseWindowMs)) {
    runtime.state = NoteState::ReleasedSuccess;
    setFeedback(lane, Feedback::ReleaseSuccess, nowMs);
    queueOutcome(OutcomeType::Success, runtime.chartIndex);
  } else {
    markFailed(static_cast<uint8_t>(slot), chartTimeMs, nowMs, true);
  }
}

int8_t GuitarHeroStage1::findEligibleNote(uint8_t lane,
                                          int32_t chartTimeMs) const {
  int8_t selected = -1;
  float selectedDistance = 1000000.0f;
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    const NoteRuntime& runtime = notes_[slot];
    if (!runtime.used || runtime.state != NoteState::Active) continue;
    const NoteChartEntry& note = chartAt(runtime.chartIndex);
    if (note.lane != lane) continue;

    const int32_t timingError =
        chartTimeMs - static_cast<int32_t>(effectiveHitTimeMs(note));
    if (timingError > static_cast<int32_t>(initialHitWindowMs) ||
        timingError < -static_cast<int32_t>(initialHitWindowMs)) {
      continue;
    }
    const float position = headPosition(note, chartTimeMs);
    const float distance = fabsf(position - targetCenterRow);
    if (distance < selectedDistance) {
      selected = static_cast<int8_t>(slot);
      selectedDistance = distance;
    }
  }
  return selected;
}

void GuitarHeroStage1::processNoteOutcomes(LedPanel&, int32_t chartTimeMs,
                                            uint32_t nowMs) {
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    NoteRuntime& runtime = notes_[slot];
    if (!runtime.used) continue;
    const NoteChartEntry& note = chartAt(runtime.chartIndex);

    if (runtime.state == NoteState::Active &&
        headPosition(note, chartTimeMs) < 3.5f) {
      markFailed(slot, chartTimeMs, nowMs, false);
    } else if (runtime.state == NoteState::CapturedSustain &&
               chartTimeMs > static_cast<int32_t>(
                   effectiveReleaseTimeMs(note) + releaseWindowMs)) {
      markFailed(slot, chartTimeMs, nowMs, true);
    }

    if (runtime.state == NoteState::CapturedTap ||
        runtime.state == NoteState::CapturedSustain ||
        runtime.state == NoteState::ReleasedSuccess ||
        runtime.state == NoteState::Failed) {
      if (noteFinished(runtime, note, chartTimeMs)) {
        releaseNoteSlot(slot);
      }
    }
  }
}

void GuitarHeroStage1::markFailed(uint8_t slot, int32_t chartTimeMs,
                                  uint32_t nowMs, bool retainCaptureCut) {
  if (slot >= maxActiveNotes || !notes_[slot].used) return;
  NoteRuntime& runtime = notes_[slot];
  if (runtime.state == NoteState::Failed) return;

  const NoteChartEntry& note = chartAt(runtime.chartIndex);
  if (retainCaptureCut) {
    runtime.captureCutOffset = max(
        runtime.captureCutOffset,
        max(0.0f, 6.5f - headPosition(note, chartTimeMs)));
  } else {
    runtime.captureCutOffset = 0.0f;
  }

  const uint8_t lane = note.lane;
  if (heldSustainNote_[lane] == static_cast<int8_t>(slot)) {
    heldSustainNote_[lane] = -1;
  }
  runtime.state = NoteState::Failed;
  setFeedback(lane, Feedback::Failure, nowMs);
  queueOutcome(OutcomeType::Failure, runtime.chartIndex);
}

void GuitarHeroStage1::render(LedPanel& panel, int32_t chartTimeMs,
                              uint32_t nowMs) {
  panel.clear();
  renderPowerSweep(panel, nowMs);
  renderTargets(panel, nowMs);
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    if (notes_[slot].used) renderNote(panel, slot, chartTimeMs);
  }
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    if (feedback_[lane] != Feedback::Normal) {
      renderTargetFeedback(panel, lane, nowMs);
    }
  }
}

void GuitarHeroStage1::renderNote(LedPanel& panel, uint8_t slot,
                                  int32_t chartTimeMs) {
  const NoteRuntime& runtime = notes_[slot];
  const NoteChartEntry& note = chartAt(runtime.chartIndex);
  const float headY = headPosition(note, chartTimeMs);
  const float endY = trailingPosition(note, chartTimeMs);
  const float bodyEnd = note.holdMs == 0
                            ? headY + static_cast<float>(tapBodyLength - 1)
                            : endY;
  const uint8_t firstRow = nearestRow(min(headY, bodyEnd));
  const uint8_t lastRow = nearestRow(max(headY, bodyEnd));
  const bool clippedToTarget = runtime.state == NoteState::CapturedTap ||
                               runtime.state == NoteState::CapturedSustain ||
                               runtime.state == NoteState::ReleasedSuccess;
  const bool failed = runtime.state == NoteState::Failed;
  const bool phraseNote = starPowerPhraseEnabled_ &&
                          runtime.chartIndex >= starPowerPhraseFirst_ &&
                          runtime.chartIndex <= starPowerPhraseLast_;
  CRGB bodyColor = phraseNote ? kStarPowerPhrase : laneColor(note.lane);
  if (starPowerActive_) {
    bodyColor = CRGB::blend(kStarPowerNote, bodyColor,
                            static_cast<uint8_t>(255U - starPowerColorScale_));
  }
  if (failed) bodyColor.nscale8_video(failureDim);

  for (uint16_t row = firstRow; row <= lastRow &&
                                   row < LedConfig::ledsPerBar;
       ++row) {
    if (clippedToTarget && row < 7) continue;
    if (failed && noteMaterialConsumed(runtime, headY, row)) continue;

    CRGB pixel = bodyColor;
    if (note.lane == 0) pixel.nscale8_video(whiteSustainBodyBrightness);
    if (note.holdMs > 0) {
      const uint8_t bodyOffset =
          nearestRow(static_cast<float>(row) - headY);
      if (enableSustainBands && bodyOffset >= bandInterval &&
          bodyOffset % bandInterval == 0) {
        pixel.nscale8_video(bandBrightness);
      }
      const bool isPressMarker = row == nearestRow(headY);
      const bool isReleaseMarker = row == nearestRow(bodyEnd);
      if ((enablePressMarker && isPressMarker) ||
          (enableReleaseMarker && isReleaseMarker)) {
        pixel = phraseNote ? kStarPowerPhraseHighlight : markerColor(note.lane);
        if (starPowerActive_) {
          pixel = CRGB::blend(kStarPowerHighlight, pixel,
                              static_cast<uint8_t>(255U - starPowerColorScale_));
        }
        if (failed) pixel.nscale8_video(failureDim);
      }
    } else if (note.lane == 0 && row == nearestRow(headY)) {
      pixel = phraseNote ? kStarPowerPhraseHighlight : markerColor(note.lane);
      if (starPowerActive_) {
        pixel = CRGB::blend(kStarPowerHighlight, pixel,
                            static_cast<uint8_t>(255U - starPowerColorScale_));
      }
      if (failed) pixel.nscale8_video(failureDim);
    }
    drawBodyPixel(panel, note.lane, row, pixel);
  }

  for (uint8_t trail = 1; trail <= trailLength; ++trail) {
    const float trailPosition = endY + trail;
    if (trailPosition < 0.0f ||
        trailPosition >= static_cast<float>(LedConfig::ledsPerBar)) {
      continue;
    }
    const uint8_t row = nearestRow(trailPosition);
    if (clippedToTarget && row < 7) continue;
    if (failed && noteMaterialConsumed(runtime, headY, row)) continue;
    const uint8_t brightness = static_cast<uint8_t>(
        ((trailLength + 1 - trail) * 255U) / (trailLength + 1));
    CRGB pixel = bodyColor;
    if (note.lane == 0) pixel.nscale8_video(whiteSustainBodyBrightness);
    pixel.nscale8_video(brightness);
    drawBodyPixel(panel, note.lane, row, pixel);
  }
}

void GuitarHeroStage1::setStarPowerVisual(bool active, uint8_t colorScale,
                                           uint32_t activationMs) {
  starPowerActive_ = active;
  starPowerColorScale_ = active ? colorScale : 0;
  if (active) starPowerActivationMs_ = activationMs;
}

void GuitarHeroStage1::setStarPowerPhrase(uint16_t firstIndex,
                                          uint16_t lastIndex, bool enabled) {
  starPowerPhraseEnabled_ = enabled;
  starPowerPhraseFirst_ = firstIndex;
  starPowerPhraseLast_ = lastIndex;
}

uint8_t GuitarHeroStage1::consumeOutcomes(Outcome* output, uint8_t capacity) {
  const uint8_t count = min<uint8_t>(capacity, outcomeCount_);
  for (uint8_t index = 0; index < count; ++index) output[index] = outcomeQueue_[index];
  for (uint8_t index = count; index < outcomeCount_; ++index) {
    outcomeQueue_[index - count] = outcomeQueue_[index];
  }
  outcomeCount_ = static_cast<uint8_t>(outcomeCount_ - count);
  return count;
}

void GuitarHeroStage1::renderPowerSweep(LedPanel& panel, uint32_t nowMs) {
  if (!starPowerActive_) return;
  const uint32_t elapsed = nowMs - starPowerActivationMs_;
  if (elapsed >= 300U) return;
  const uint8_t center = static_cast<uint8_t>((elapsed * 59U) / 300U);
  for (uint8_t bar = 0; bar < laneCount; ++bar) {
    for (int8_t offset = -1; offset <= 1; ++offset) {
      const int16_t row = static_cast<int16_t>(center) + offset;
      if (row < 0 || row >= LedConfig::ledsPerBar) continue;
      CRGB color(12, 80, 100);
      color.nscale8_video(offset == 0 ? 150 : 70);
      panel.setBarPixel(bar, static_cast<uint16_t>(row), color);
    }
  }
}

void GuitarHeroStage1::renderTargets(LedPanel& panel, uint32_t) {
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    const CRGB color = laneColor(lane);
    drawTargetPixel(panel, lane, targetSideRows,
                    scaledColor(color, targetSideBrightness));
    drawTargetPixel(panel, lane, targetCenterRow, color);
    drawTargetPixel(panel, lane, targetOuterRow,
                    scaledColor(color, targetSideBrightness));
  }
}

void GuitarHeroStage1::renderTargetFeedback(LedPanel& panel, uint8_t lane,
                                             uint32_t nowMs) {
  const Feedback feedback = feedback_[lane];
  const uint32_t elapsed = nowMs - feedbackStartedMs_[lane];
  if (feedback == Feedback::Success || feedback == Feedback::ReleaseSuccess) {
    if (elapsed < targetFlashMs) {
      drawTargetPixel(panel, lane, targetSideRows, kSuccessSide);
      drawTargetPixel(panel, lane, targetCenterRow, kSuccessCenter);
      drawTargetPixel(panel, lane, targetOuterRow, kSuccessSide);
    } else if (feedback == Feedback::Success &&
               heldSustainNote_[lane] >= 0) {
      drawTargetPixel(panel, lane, targetSideRows,
                      scaledColor(kSuccessSide, 128));
      drawTargetPixel(panel, lane, targetCenterRow,
                      scaledColor(kSuccessCenter, 128));
      drawTargetPixel(panel, lane, targetOuterRow,
                      scaledColor(kSuccessSide, 128));
    } else {
      feedback_[lane] = Feedback::Normal;
    }
    return;
  }

  if (feedback == Feedback::Failure) {
    const uint8_t centerScale = elapsed < 60 ? 255
                                : elapsed < 100 ? 110
                                : elapsed < 160 ? 255
                                                : 110;
    const uint8_t sideScale = elapsed < 60 ? 140
                              : elapsed < 100 ? 64
                              : elapsed < 160 ? 140
                                              : 64;
    drawTargetPixel(panel, lane, targetSideRows,
                    scaledColor(kFailure, sideScale));
    drawTargetPixel(panel, lane, targetCenterRow,
                    scaledColor(kFailure, centerScale));
    drawTargetPixel(panel, lane, targetOuterRow,
                    scaledColor(kFailure, sideScale));
    if (elapsed >= failureDurationMs) feedback_[lane] = Feedback::Normal;
    return;
  }

  feedback_[lane] = Feedback::Normal;
}

void GuitarHeroStage1::setFeedback(uint8_t lane, Feedback feedback,
                                   uint32_t nowMs) {
  if (feedback == Feedback::Failure) {
    pendingFailureMask_ |= static_cast<uint8_t>(1U << lane);
    return;
  }
  pendingFailureMask_ &= static_cast<uint8_t>(~(1U << lane));
  feedback_[lane] = feedback;
  feedbackStartedMs_[lane] = nowMs;
  feedbackUntilMs_[lane] = nowMs + targetFlashMs;
}

void GuitarHeroStage1::serviceFailureFeedback(uint32_t nowMs) {
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    if (feedback_[lane] == Feedback::Failure) return;
  }
  if (pendingFailureMask_ == 0) return;

  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    const uint8_t bit = static_cast<uint8_t>(1U << lane);
    if (!(pendingFailureMask_ & bit)) continue;
    pendingFailureMask_ &= static_cast<uint8_t>(~bit);
    feedback_[lane] = Feedback::Failure;
    feedbackStartedMs_[lane] = nowMs;
    feedbackUntilMs_[lane] = nowMs + failureDurationMs;
    return;
  }
}

float GuitarHeroStage1::headPosition(const NoteChartEntry& note,
                                     int32_t chartTimeMs) const {
  const int32_t relativeMs =
      static_cast<int32_t>(effectiveHitTimeMs(note)) - chartTimeMs;
  return static_cast<float>(targetCenterRow) +
         (54.0f * static_cast<float>(relativeMs)) /
             static_cast<float>(travelTimeMs);
}

float GuitarHeroStage1::trailingPosition(const NoteChartEntry& note,
                                         int32_t chartTimeMs) const {
  const int64_t releaseTime = effectiveReleaseTimeMs(note);
  const int64_t relativeMs = releaseTime - chartTimeMs;
  return static_cast<float>(targetCenterRow) +
         (54.0f * static_cast<float>(relativeMs)) /
             static_cast<float>(travelTimeMs);
}

bool GuitarHeroStage1::noteVisible(const NoteRuntime& runtime,
                                   const NoteChartEntry& note,
                                   int32_t chartTimeMs) const {
  const float headY = headPosition(note, chartTimeMs);
  const float endY = note.holdMs == 0
                         ? headY + static_cast<float>(tapBodyLength - 1)
                         : trailingPosition(note, chartTimeMs);
  const float top = max(headY, endY) + trailLength;
  const bool clipped = runtime.state == NoteState::CapturedTap ||
                        runtime.state == NoteState::CapturedSustain ||
                        runtime.state == NoteState::ReleasedSuccess;
  return clipped ? top >= 4.0f : top >= 0.0f;
}

bool GuitarHeroStage1::noteFinished(const NoteRuntime& runtime,
                                    const NoteChartEntry& note,
                                    int32_t chartTimeMs) const {
  return !noteVisible(runtime, note, chartTimeMs);
}

bool GuitarHeroStage1::noteMaterialConsumed(const NoteRuntime& runtime,
                                            float headY, float row) const {
  return (row - headY) <= runtime.captureCutOffset;
}

int8_t GuitarHeroStage1::allocateNoteSlot(uint16_t chartIndex) {
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    if (notes_[slot].used) continue;
    notes_[slot].used = true;
    notes_[slot].chartIndex = chartIndex;
    notes_[slot].state = NoteState::Active;
    notes_[slot].captureCutOffset = 0.0f;
    ++activeSlotCount_;
    return static_cast<int8_t>(slot);
  }
  return -1;
}

void GuitarHeroStage1::releaseNoteSlot(uint8_t slot) {
  if (slot >= maxActiveNotes || !notes_[slot].used) return;
  notes_[slot] = NoteRuntime{};
  if (activeSlotCount_ > 0) --activeSlotCount_;
}

void GuitarHeroStage1::updateChartCompletion(int32_t chartTimeMs) {
  if (chartComplete_ || nextChartIndex_ < chart_.noteCount ||
      activeSlotCount_ != 0 ||
      chartTimeMs < static_cast<int32_t>(effectiveLastReleaseMs())) {
    return;
  }
  chartComplete_ = true;
}

void GuitarHeroStage1::queueOutcome(OutcomeType type, uint16_t chartIndex) {
  if (outcomeCount_ >= outcomeQueueCapacity) {
    ++droppedOutcomeCount_;
    return;
  }
  outcomeQueue_[outcomeCount_++] = Outcome{type, chartIndex};
}

bool GuitarHeroStage1::hasAttributableNote(uint8_t lane,
                                           int32_t chartTimeMs) const {
  static constexpr int32_t attributionWindowMs = 300;
  for (uint8_t slot = 0; slot < maxActiveNotes; ++slot) {
    const NoteRuntime& runtime = notes_[slot];
    if (!runtime.used || runtime.state != NoteState::Active) continue;
    const NoteChartEntry& note = chartAt(runtime.chartIndex);
    if (note.lane != lane) continue;
    const int32_t error =
        chartTimeMs - static_cast<int32_t>(effectiveHitTimeMs(note));
    if (error >= -attributionWindowMs && error <= attributionWindowMs) {
      return true;
    }
  }
  return false;
}

void GuitarHeroStage1::drawBodyPixel(LedPanel& panel, uint8_t lane,
                                     uint16_t row, const CRGB& color) {
  panel.blendBarPixelByMaximum(lane, row, color);
}

void GuitarHeroStage1::drawTargetPixel(LedPanel& panel, uint8_t lane,
                                        uint8_t row, const CRGB& color) {
  panel.setBarPixel(lane, row, color);
}

CRGB GuitarHeroStage1::laneColor(uint8_t lane) {
  return lane < laneCount ? kLaneColors[lane] : CRGB::Black;
}

CRGB GuitarHeroStage1::markerColor(uint8_t lane) {
  if (lane == 0) return CRGB::White;
  CRGB marker = laneColor(lane);
  marker.r = static_cast<uint8_t>(
      marker.r + ((255U - marker.r) * markerWhiteMix) / 255U);
  marker.g = static_cast<uint8_t>(
      marker.g + ((255U - marker.g) * markerWhiteMix) / 255U);
  marker.b = static_cast<uint8_t>(
      marker.b + ((255U - marker.b) * markerWhiteMix) / 255U);
  return marker;
}

CRGB GuitarHeroStage1::scaledColor(const CRGB& color, uint8_t scale) {
  CRGB scaled = color;
  scaled.nscale8_video(scale);
  return scaled;
}

uint8_t GuitarHeroStage1::nearestRow(float position) {
  if (position <= 0.0f) return 0;
  if (position >= static_cast<float>(LedConfig::ledsPerBar - 1)) {
    return LedConfig::ledsPerBar - 1;
  }
  return static_cast<uint8_t>(floorf(position + 0.5f));
}

bool GuitarHeroStage1::inTargetWindow(float position) {
  return position >= 3.5f && position < 6.5f;
}

int32_t GuitarHeroStage1::signedTimeDelta(uint32_t timestamp,
                                          uint32_t reference) {
  return static_cast<int32_t>(timestamp - reference);
}
