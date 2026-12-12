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

constexpr uint32_t kChartEntryTimes[] = {
    2200, 3400, 4600, 5800, 7000, 8400, 10000, 12000, 14100,
    15000, 17000, 18400, 19100, 20300, 22000, 23100, 25300,
};
constexpr uint8_t kChartLanes[] = {
    0, 1, 2, 3, 4, 1, 3, 2, 0, 4, 4, 2, 2, 1, 3, 4, 0,
};
constexpr uint16_t kChartHolds[] = {
    0, 0, 0, 0, 0, 400, 750, 1200, 1600, 0, 600, 0, 0, 900, 0, 1400,
    0,
};

static_assert(sizeof(kChartEntryTimes) / sizeof(kChartEntryTimes[0]) == 17,
              "Guitar Hero chart time count changed");
}  // namespace

const GuitarHeroStage1::NoteChartEntry GuitarHeroStage1::chart_[chartCount] = {
    {kChartEntryTimes[0], kChartLanes[0], kChartHolds[0]},
    {kChartEntryTimes[1], kChartLanes[1], kChartHolds[1]},
    {kChartEntryTimes[2], kChartLanes[2], kChartHolds[2]},
    {kChartEntryTimes[3], kChartLanes[3], kChartHolds[3]},
    {kChartEntryTimes[4], kChartLanes[4], kChartHolds[4]},
    {kChartEntryTimes[5], kChartLanes[5], kChartHolds[5]},
    {kChartEntryTimes[6], kChartLanes[6], kChartHolds[6]},
    {kChartEntryTimes[7], kChartLanes[7], kChartHolds[7]},
    {kChartEntryTimes[8], kChartLanes[8], kChartHolds[8]},
    {kChartEntryTimes[9], kChartLanes[9], kChartHolds[9]},
    {kChartEntryTimes[10], kChartLanes[10], kChartHolds[10]},
    {kChartEntryTimes[11], kChartLanes[11], kChartHolds[11]},
    {kChartEntryTimes[12], kChartLanes[12], kChartHolds[12]},
    {kChartEntryTimes[13], kChartLanes[13], kChartHolds[13]},
    {kChartEntryTimes[14], kChartLanes[14], kChartHolds[14]},
    {kChartEntryTimes[15], kChartLanes[15], kChartHolds[15]},
    {kChartEntryTimes[16], kChartLanes[16], kChartHolds[16]},
};

void GuitarHeroStage1::begin(LedPanel& panel, ButtonInputs& buttons,
                             uint32_t nowMs) {
  panel.clear();
  resetChart(buttons, nowMs);
  render(panel, 0, nowMs);
  panel.showIfDirty();
}

void GuitarHeroStage1::stop(LedPanel& panel) { panel.clear(); }

void GuitarHeroStage1::resetChart(ButtonInputs& buttons, uint32_t nowMs) {
  chartEpochMs_ = nowMs;
  loopGapStartedMs_ = 0;
  waitingForLoop_ = false;
  pendingFailureMask_ = 0;
  for (uint8_t index = 0; index < chartCount; ++index) {
    notes_[index] = NoteRuntime{};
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
                              uint32_t nowMs) {
  uint32_t elapsedMs = nowMs - chartEpochMs_;

  if (waitingForLoop_) {
    if (nowMs - loopGapStartedMs_ >= loopGapMs) {
      resetChart(buttons, nowMs);
      // resetChart starts a new timeline. Do not continue this update using
      // the elapsed time from the completed chart, or all notes can be
      // activated/finished immediately and the next chart appears blank.
      elapsedMs = nowMs - chartEpochMs_;
    } else {
      render(panel, elapsedMs, nowMs);
      panel.showIfDirty();
      return;
    }
  }

  activateSpawnedNotes(elapsedMs);
  processInput(panel, buttons, nowMs, elapsedMs);
  processNoteOutcomes(panel, elapsedMs, nowMs);
  serviceFailureFeedback(nowMs);
  render(panel, elapsedMs, nowMs);
  panel.showIfDirty();

  bool allComplete = true;
  uint32_t latestFeedback = nowMs;
  for (uint8_t index = 0; index < chartCount; ++index) {
    if (notes_[index].state != NoteState::Complete) allComplete = false;
  }
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    latestFeedback = max(latestFeedback, feedbackUntilMs_[lane]);
  }
  if (allComplete && nowMs >= latestFeedback && !waitingForLoop_) {
    waitingForLoop_ = true;
    loopGapStartedMs_ = nowMs;
  }
}

void GuitarHeroStage1::activateSpawnedNotes(uint32_t elapsedMs) {
  for (uint8_t index = 0; index < chartCount; ++index) {
    if (notes_[index].state != NoteState::Pending) continue;
    if (elapsedMs + travelTimeMs >= chart_[index].hitTimeMs) {
      notes_[index].state = NoteState::Active;
    }
  }
}

void GuitarHeroStage1::processInput(LedPanel& panel, ButtonInputs& buttons,
                                    uint32_t nowMs, uint32_t elapsedMs) {
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    const ControlButton button = static_cast<ControlButton>(lane);
    if (!buttons.changed(button)) continue;
    const int64_t eventAbsoluteMs =
        static_cast<int64_t>(buttons.changedAt(button)) + inputCalibrationMs;
    const uint32_t eventElapsedMs = static_cast<uint32_t>(
        eventAbsoluteMs - static_cast<int64_t>(chartEpochMs_));

    if (buttons.pressed(button)) {
      if (!pressLocked_[lane]) {
        pressLocked_[lane] = true;
        handlePress(panel, lane, eventElapsedMs, nowMs);
      }
    } else {
      pressLocked_[lane] = false;
      handleRelease(lane, eventElapsedMs, nowMs);
    }
  }
  (void)elapsedMs;
}

void GuitarHeroStage1::handlePress(LedPanel&, uint8_t lane,
                                   uint32_t eventElapsedMs,
                                   uint32_t nowMs) {
  if (heldSustainNote_[lane] >= 0) return;
  const int8_t index = findEligibleNote(lane, eventElapsedMs);
  if (index < 0) return;

  NoteRuntime& runtime = notes_[index];
  const NoteChartEntry& note = chart_[index];
  if (note.holdMs == 0) {
    runtime.state = NoteState::CapturedTap;
    runtime.captureCutOffset = max(0.0f, 6.5f -
                                            headPosition(note, eventElapsedMs));
    setFeedback(lane, Feedback::Success, nowMs);
    return;
  }

  runtime.state = NoteState::CapturedSustain;
  runtime.captureCutOffset = max(0.0f, 6.5f -
                                          headPosition(note, eventElapsedMs));
  heldSustainNote_[lane] = index;
  setFeedback(lane, Feedback::Success, nowMs);
}

void GuitarHeroStage1::handleRelease(uint8_t lane, uint32_t eventElapsedMs,
                                      uint32_t nowMs) {
  const int8_t index = heldSustainNote_[lane];
  heldSustainNote_[lane] = -1;
  if (index < 0) return;

  NoteRuntime& runtime = notes_[index];
  if (runtime.state != NoteState::CapturedSustain) return;

  const float releasePosition =
      trailingPosition(chart_[index], eventElapsedMs);
  if (inTargetWindow(releasePosition)) {
    runtime.state = NoteState::ReleasedSuccess;
    setFeedback(lane, Feedback::ReleaseSuccess, nowMs);
  } else {
    markFailed(static_cast<uint8_t>(index), eventElapsedMs, nowMs, true);
  }
}

int8_t GuitarHeroStage1::findEligibleNote(uint8_t lane,
                                          uint32_t eventElapsedMs) const {
  int8_t selected = -1;
  float selectedDistance = 1000000.0f;
  for (uint8_t index = 0; index < chartCount; ++index) {
    const NoteRuntime& runtime = notes_[index];
    if (chart_[index].lane != lane) continue;
    if (runtime.state != NoteState::Pending &&
        runtime.state != NoteState::Active) {
      continue;
    }
    const int64_t timingError =
        static_cast<int64_t>(eventElapsedMs) - chart_[index].hitTimeMs;
    if (abs(timingError) > initialHitWindowMs) continue;
    const float position = headPosition(chart_[index], eventElapsedMs);
    const float distance = fabsf(position - targetCenterRow);
    if (distance < selectedDistance) {
      selected = static_cast<int8_t>(index);
      selectedDistance = distance;
    }
  }
  return selected;
}

void GuitarHeroStage1::processNoteOutcomes(LedPanel&, uint32_t elapsedMs,
                                            uint32_t nowMs) {
  for (uint8_t index = 0; index < chartCount; ++index) {
    NoteRuntime& runtime = notes_[index];
    const NoteChartEntry& note = chart_[index];
    if (runtime.state == NoteState::Active &&
        headPosition(note, elapsedMs) < 3.5f) {
      markFailed(index, elapsedMs, nowMs, false);
    } else if (runtime.state == NoteState::CapturedSustain &&
               trailingPosition(note, elapsedMs) < 3.5f) {
      markFailed(index, elapsedMs, nowMs, true);
    }

    if (runtime.state == NoteState::CapturedTap ||
        runtime.state == NoteState::CapturedSustain ||
        runtime.state == NoteState::ReleasedSuccess ||
        runtime.state == NoteState::Failed) {
      if (noteFinished(runtime, note, elapsedMs)) {
        runtime.state = NoteState::Complete;
      }
    }
  }
}

void GuitarHeroStage1::markFailed(uint8_t index, uint32_t elapsedMs,
                                  uint32_t nowMs, bool retainCaptureCut) {
  NoteRuntime& runtime = notes_[index];
  if (runtime.state == NoteState::Failed ||
      runtime.state == NoteState::Complete) {
    return;
  }
  if (retainCaptureCut) {
    runtime.captureCutOffset = max(
        runtime.captureCutOffset,
        max(0.0f, 6.5f - headPosition(chart_[index], elapsedMs)));
  } else {
    runtime.captureCutOffset = 0.0f;
  }
  const uint8_t lane = chart_[index].lane;
  if (heldSustainNote_[lane] == static_cast<int8_t>(index)) {
    heldSustainNote_[lane] = -1;
  }
  runtime.state = NoteState::Failed;
  setFeedback(lane, Feedback::Failure, nowMs);
}

void GuitarHeroStage1::render(LedPanel& panel, uint32_t elapsedMs,
                              uint32_t nowMs) {
  panel.clear();
  renderTargets(panel, nowMs);
  for (uint8_t index = 0; index < chartCount; ++index) {
    renderNote(panel, index, elapsedMs);
  }
  for (uint8_t lane = 0; lane < laneCount; ++lane) {
    if (feedback_[lane] != Feedback::Normal) {
      renderTargetFeedback(panel, lane, nowMs);
    }
  }
}

void GuitarHeroStage1::renderNote(LedPanel& panel, uint8_t index,
                                  uint32_t elapsedMs) {
  const NoteRuntime& runtime = notes_[index];
  if (runtime.state == NoteState::Pending ||
      runtime.state == NoteState::Complete) {
    return;
  }

  const NoteChartEntry& note = chart_[index];
  const float headY = headPosition(note, elapsedMs);
  const float endY = trailingPosition(note, elapsedMs);
  const float bodyEnd = note.holdMs == 0
                            ? headY + static_cast<float>(tapBodyLength - 1)
                            : endY;
  const uint8_t firstRow = nearestRow(min(headY, bodyEnd));
  const uint8_t lastRow = nearestRow(max(headY, bodyEnd));
  const bool clippedToTarget = runtime.state == NoteState::CapturedTap ||
                               runtime.state == NoteState::CapturedSustain ||
                               runtime.state == NoteState::ReleasedSuccess;
  const bool failed = runtime.state == NoteState::Failed;
  CRGB bodyColor = laneColor(note.lane);
  if (failed) bodyColor.nscale8_video(failureDim);

  for (uint16_t row = firstRow; row <= lastRow && row < LedConfig::ledsPerBar;
       ++row) {
    if (clippedToTarget && row < 7) continue;
    if (failed && noteMaterialConsumed(runtime, headY, row)) continue;

    CRGB pixel = bodyColor;
    if (note.lane == 0) {
      // Keep the white note body visibly separate from its moving marker.
      // This also applies to white tap notes, which otherwise had no
      // brightness contrast at their leading edge.
      pixel.nscale8_video(whiteSustainBodyBrightness);
    }
    if (note.holdMs > 0) {
      const uint8_t bodyOffset = nearestRow(static_cast<float>(row) - headY);
      if (enableSustainBands && bodyOffset >= bandInterval &&
          bodyOffset % bandInterval == 0) {
        pixel.nscale8_video(bandBrightness);
      }
      const bool isPressMarker = row == nearestRow(headY);
      const bool isReleaseMarker = row == nearestRow(bodyEnd);
      if ((enablePressMarker && isPressMarker) ||
          (enableReleaseMarker && isReleaseMarker)) {
        pixel = markerColor(note.lane);
        if (failed) pixel.nscale8_video(failureDim);
      }
    } else if (note.lane == 0 && row == nearestRow(headY)) {
      // Give the white tap a distinct moving leading pixel as well.
      pixel = markerColor(note.lane);
      if (failed) pixel.nscale8_video(failureDim);
    }
    drawBodyPixel(panel, note.lane, row, pixel);
  }

  for (uint8_t trail = 1; trail <= trailLength; ++trail) {
    const float trailPosition = endY + trail;
    // Do not clamp off-panel trail pixels to the top/bottom LED. A note that
    // is still entering from above would otherwise leave a stationary pixel
    // at row 59 until the trail enters the panel.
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
  // A valid hit always overrides stale failure feedback for that lane.
  pendingFailureMask_ &= static_cast<uint8_t>(~(1U << lane));
  feedback_[lane] = feedback;
  feedbackStartedMs_[lane] = nowMs;
  feedbackUntilMs_[lane] = nowMs +
      ((feedback == Feedback::Failure) ? failureDurationMs : targetFlashMs);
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
                                     uint32_t elapsedMs) const {
  const int64_t relativeMs = static_cast<int64_t>(note.hitTimeMs) -
                             static_cast<int64_t>(elapsedMs);
  return static_cast<float>(targetCenterRow) +
         (54.0f * static_cast<float>(relativeMs)) /
             static_cast<float>(travelTimeMs);
}

float GuitarHeroStage1::trailingPosition(const NoteChartEntry& note,
                                         uint32_t elapsedMs) const {
  const int64_t releaseTime =
      static_cast<int64_t>(note.hitTimeMs) + note.holdMs;
  const int64_t relativeMs = releaseTime - static_cast<int64_t>(elapsedMs);
  return static_cast<float>(targetCenterRow) +
         (54.0f * static_cast<float>(relativeMs)) /
             static_cast<float>(travelTimeMs);
}

bool GuitarHeroStage1::noteVisible(const NoteRuntime& runtime,
                                   const NoteChartEntry& note,
                                   uint32_t elapsedMs) const {
  const float headY = headPosition(note, elapsedMs);
  const float endY = note.holdMs == 0
                         ? headY + static_cast<float>(tapBodyLength - 1)
                         : trailingPosition(note, elapsedMs);
  const float top = max(headY, endY) + trailLength;
  const bool clipped = runtime.state == NoteState::CapturedTap ||
                        runtime.state == NoteState::CapturedSustain ||
                        runtime.state == NoteState::ReleasedSuccess;
  return clipped ? top >= 4.0f : top >= 0.0f;
}

bool GuitarHeroStage1::noteFinished(const NoteRuntime& runtime,
                                    const NoteChartEntry& note,
                                    uint32_t elapsedMs) const {
  return !noteVisible(runtime, note, elapsedMs);
}

bool GuitarHeroStage1::noteMaterialConsumed(const NoteRuntime& runtime,
                                            float headY, float row) const {
  return (row - headY) <= runtime.captureCutOffset;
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
