#pragma once

#include <stdint.h>

namespace EqBlendConfig {
struct Channel {
  float attackMs, releaseMs;
  float noiseRms, noiseLearnMs;
  float referenceMin, referenceStart, referenceMax;
};

// Noise seeds in native 12-bit RMS counts, from the 9008 silence gates.
// References use the existing attenuation-compensated amplitude scale.
constexpr Channel bass     = {10, 80, 13.5f, 1500, 2, 24, 8191};
constexpr Channel wideband = {10, 80, 13.8f, 1500, 2, 24, 8191};
constexpr uint32_t noiseSettleMs = 500;
constexpr float powerAverageMs = 180;
constexpr float gateFullExcessPower = 0.70f;  // fraction of noise power
constexpr float referenceLearnGate = 0.08f;
constexpr float referenceRiseMs = 1200;
constexpr float referenceFallMs = 1400;
constexpr float nominalLevel = 0.72f;  // ~76% after the existing gamma
constexpr float knee = 0.72f;

constexpr uint32_t evaluationMs = 1000;
constexpr uint8_t evaluationBuckets = 3;  // trailing 3 seconds
constexpr float variationScale = 0.40f;
constexpr float contrastScale = 0.90f;
constexpr float variationWeight = 0.45f;
constexpr float contrastWeight = 0.30f;
constexpr float onsetWeight = 0.25f;
constexpr float onsetRise = 0.28f;
constexpr uint32_t onsetSpacingMs = 140;
constexpr float usefulOnsetsPerSecond = 1.5f;
constexpr float excessiveOnsetsPerSecond = 5.0f;
constexpr float reliableExcessPower = 0.90f;
constexpr float minimumEvidence = 0.18f;
constexpr float minimumScore = 0.16f;
constexpr float preferMargin = 0.12f;
constexpr float balanceMargin = 0.06f;
constexpr uint8_t consecutiveVotes = 2;
constexpr uint32_t minimumPreferenceMs = 3000;
constexpr uint32_t transitionMs = 1200;
// Song playback time, including the final crossfade. Tempo stays adaptive.
constexpr uint32_t mixLockMs = 15000;

// A2 always receives the complement, including during a crossfade.
constexpr float preferBassA0 = 0.75f;
constexpr float balancedA0 = 0.50f;
constexpr float preferWidebandA0 = 0.25f;
// Track the phase of recurring onsets. Keep moving at the 120 BPM
// subdivision rate while the tempo is uncertain.
constexpr uint16_t minimumBpm = 60;
constexpr uint16_t maximumBpm = 180;
constexpr uint8_t stepsPerBeat = 8;
constexpr uint32_t fallbackStepUs = 62500;
constexpr uint32_t beatToleranceUs = 45000;
constexpr float lockConfidence = 0.72f;
constexpr float holdConfidence = 0.56f;
constexpr float bassTimingBias = 0.08f;
constexpr uint32_t tempoReportMs = 5000;
constexpr bool logTempo = true;

// Adjust only the playback display. Keep some headroom for strong peaks.
constexpr float targetFill = 0.60f;
constexpr float initialHeightGain = 0.78f;
constexpr float minimumHeightGain = 0.60f;
constexpr float maximumHeightGain = 0.88f;
constexpr float fillResponseSeconds = 3.0f;
constexpr float visualGain = 1.0f;
constexpr float visualGamma = 0.85f;
constexpr float visualRiseTauSeconds = 0.025f;
constexpr float visualFallTauSeconds = 0.100f;
constexpr uint32_t pauseRetractionMs = 350;  // Dedicated Equalizer only.
constexpr bool logPreferences = true;
constexpr bool logVerbose = false;

constexpr bool validChannel(const Channel& c) {
  return c.attackMs > 0 && c.releaseMs > 0 && c.noiseRms > 0 && c.noiseLearnMs > 0 &&
         c.referenceMin > 0 && c.referenceMin <= c.referenceStart &&
         c.referenceStart <= c.referenceMax;
}
static_assert(mixLockMs >= transitionMs, "Allow the last mix change to finish");
static_assert(holdConfidence > 0 && holdConfidence <= lockConfidence &&
              lockConfidence <= 1 && beatToleranceUs > 0 && beatToleranceUs < onsetSpacingMs * 500U,
              "Invalid beat matching thresholds");
static_assert(minimumBpm && minimumBpm < maximumBpm && stepsPerBeat &&
              maximumBpm * stepsPerBeat <= 3000 && fallbackStepUs >= 20000,
              "EQ needs at least one 20 ms measurement per subdivision");
static_assert(minimumHeightGain <= initialHeightGain && initialHeightGain <= maximumHeightGain &&
              targetFill > 0 && targetFill < 1 && fillResponseSeconds > 0 && visualGain > 0,
              "Invalid height controls");
static_assert(validChannel(bass) && validChannel(wideband), "Invalid EQ channel");
static_assert(preferWidebandA0 > 0 && preferWidebandA0 < balancedA0 &&
              balancedA0 < preferBassA0 && preferBassA0 < 1, "Invalid blend");
static_assert(evaluationBuckets > 0 && evaluationMs && transitionMs &&
              balanceMargin < preferMargin && knee < 1, "Invalid EQ tuning");
}  // namespace EqBlendConfig
