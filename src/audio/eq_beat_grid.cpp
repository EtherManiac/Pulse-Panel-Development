#include "audio/eq_beat_grid.h"

#include <algorithm>

namespace cfg = EqBlendConfig;

void EqBeatGrid::reset() {
  bass_ = {};
  wide_ = {};
  clock_ = nullptr;
  periodUs_ = 0;
  stepUs_ = cfg::fallbackStepUs;
  gain_ = cfg::initialHeightGain;
  confidence_ = 0;
  pause();
}

void EqBeatGrid::pause() {
  pending_ = held_ = 0;
  running_ = false;
}

bool EqBeatGrid::Rhythm::recent(uint32_t nowUs) const {
  return periodUs && nowUs - anchorUs <= 2 * periodUs + cfg::beatToleranceUs;
}

void EqBeatGrid::Rhythm::add(uint32_t nowUs) {
  constexpr uint32_t shortest = 60000000UL / cfg::maximumBpm;
  constexpr uint32_t longest = 60000000UL / cfg::minimumBpm;
  constexpr uint8_t span = 7;
  if (count && nowUs - peaks[0] > span * longest) count = 0;
  if (count < capacity) ++count;
  for (int i = count - 1; i > 0; --i) peaks[i] = peaks[i - 1];
  peaks[0] = nowUs;
  if (count < 5) return;

  // Fit the latest peak against earlier ones over several beats. A long
  // interval divided by the beat count reduces 20 ms timestamp jitter.
  float best = 0;
  uint32_t bestPeriod = 0;
  for (uint8_t i = 3; i < count; ++i) {
    const uint32_t age = nowUs - peaks[i];
    for (uint8_t n = 3; n <= span; ++n) {
      const uint32_t trial = age / n;
      if (trial < shortest - 10000 || trial > longest + 10000) continue;
      const uint32_t period = std::max(shortest, std::min(longest, trial));
      const uint32_t tolerance = std::min(cfg::beatToleranceUs, period / 9);
      uint8_t hits = 0, slots = 0;
      uint32_t error = 0;
      float extra = 0;
      for (uint8_t j = 1; j < count; ++j) {
        const uint32_t gap = nowUs - peaks[j];
        const uint32_t beat = (gap + period / 2) / period;
        if (beat > span) {
          slots = span;
          break;
        }
        slots = beat;
        const uint32_t expected = beat * period;
        const uint32_t delta = gap > expected ? gap - expected : expected - gap;
        if (beat && delta <= tolerance) {
          ++hits;
          error += delta;
        } else {
          // Regular halfway notes are less disruptive than off-grid hits.
          extra += delta + tolerance >= period / 2 ? 0.20f : 0.55f;
        }
      }
      if (hits < 4) continue;
      const float accuracy = 1.0f - 0.15f * error / (hits * tolerance);
      const float score = accuracy * hits / (slots + extra);
      if (score >= best) {
        best = score;
        bestPeriod = period;
      }
    }
  }
  // An isolated syncopated peak must not move a good clock off phase.
  const bool consistent = bestPeriod > periodUs * 0.94f && bestPeriod < periodUs * 1.06f;
  if (best >= cfg::lockConfidence || (consistent && best >= cfg::holdConfidence) ||
      !recent(nowUs)) {
    // A marginal fit needs a subsequent peak on its predicted beat.
    // A clean run of evenly spaced peaks can lock immediately.
    const uint32_t gap = nowUs - anchorUs;
    const uint32_t expected = gap > periodUs + periodUs / 2 ? 2 * periodUs : periodUs;
    const uint32_t error = gap > expected ? gap - expected : expected - gap;
    confirmed = best >= 0.90f ||
                (consistent && recent(nowUs) && error <= cfg::beatToleranceUs &&
                 (confirmed || confidence >= cfg::lockConfidence));
    confidence = best;
    periodUs = bestPeriod;
    anchorUs = nowUs;
  }
}

void EqBeatGrid::track(uint32_t nowUs) {
  const float bassScore = bass_.recent(nowUs) ? bass_.confidence : 0;
  const float wideScore = wide_.recent(nowUs) ? wide_.confidence : 0;
  const Rhythm* next = nullptr;
  const bool bassReady = bass_.confirmed &&
      bassScore >= (clock_ == &bass_ ? cfg::holdConfidence : cfg::lockConfidence);
  const bool wideReady = wide_.confirmed &&
      wideScore >= (clock_ == &wide_ ? cfg::holdConfidence : cfg::lockConfidence);
  if (bassReady && (!wideReady || bassScore + cfg::bassTimingBias >= wideScore)) {
    next = &bass_;
  } else if (wideReady) {
    next = &wide_;
  }
  if (!next) {
    confidence_ = std::max(bassScore, wideScore);
    if (clock_) {
      clock_ = nullptr;
      periodUs_ = 0;
      stepUs_ = cfg::fallbackStepUs;
      nextUs_ = lastTickUs_ + stepUs_;
    }
    return;
  }
  if (next == clock_ && next->anchorUs != nowUs) return;

  const bool acquiring = next != clock_;
  clock_ = next;
  confidence_ = next->confidence;
  periodUs_ = acquiring ? next->periodUs : (3 * periodUs_ + next->periodUs) / 4;
  stepUs_ = periodUs_ / cfg::stepsPerBeat;
  // Align the nearest subdivision to this onset. Limit phase corrections
  // when already locked so a late hit cannot produce a second rapid tick.
  const int32_t step = stepUs_;
  int32_t error = int32_t(next->anchorUs - nextUs_) % step;
  if (error > step / 2) error -= step;
  if (error < -step / 2) error += step;
  if (!acquiring) error = std::max(-step / 4, std::min(step / 4, error));
  nextUs_ += error;
}

bool EqBeatGrid::sample(uint32_t nowUs, bool bassOnset, bool wideOnset,
                        float combined, float display) {
  if (bassOnset) bass_.add(nowUs);
  if (wideOnset) wide_.add(nowUs);
  track(nowUs);
  if (!running_ || nowUs - lastTickUs_ > 250000) {
    running_ = true;
    lastTickUs_ = nowUs;
    nextUs_ = nowUs + stepUs_;
    pending_ = held_ = combined;
    return true;
  }
  pending_ = std::max(pending_, combined);
  if (int32_t(nowUs - nextUs_) < 0) return false;

  // Advance from the scheduled boundary, never the late rendering time.
  // Skip missed boundaries without replaying a burst of stale peaks.
  nextUs_ += (1 + (nowUs - nextUs_) / stepUs_) * stepUs_;
  const uint32_t elapsed = nowUs - lastTickUs_;
  lastTickUs_ = nowUs;
  held_ = pending_;
  pending_ = 0;
  // Trim the observed smoothed height slowly. Freeze through silence and
  // quiet passages so a break cannot turn up the next attack.
  if (held_ > 0.25f && display > 0.20f) {
    gain_ += (cfg::targetFill - display / cfg::visualGain) *
             (elapsed * 0.000001f / cfg::fillResponseSeconds);
    gain_ = std::max(cfg::minimumHeightGain, std::min(cfg::maximumHeightGain, gain_));
  }
  return true;
}

const char* EqBeatGrid::source() const {
  return !clock_ ? "FALLBACK" : clock_ == &bass_ ? "A0" : "A2";
}
