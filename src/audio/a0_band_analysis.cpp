#include "audio/a0_band_analysis.h"

#include <math.h>

namespace {
constexpr float sampleRateHz = 4000.0f;
constexpr float dcBlockerPole = 0.995f;
constexpr float pi = 3.14159265358979323846f;
constexpr float bandLowHz[A0BandAnalysis::bandCount] =
    {30.0f, 80.0f, 160.0f, 320.0f, 640.0f};
constexpr float bandHighHz[A0BandAnalysis::bandCount] =
    {80.0f, 160.0f, 320.0f, 640.0f, 1280.0f};
}

float A0BandAnalysis::Biquad::process(float input) {
  const float output = b0 * input + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
  x2 = x1;
  x1 = input;
  y2 = y1;
  y1 = output;
  return output;
}

A0BandAnalysis::A0BandAnalysis() { reset(); }

void A0BandAnalysis::configureFilters() {
  for (uint8_t i = 0; i < bandCount; ++i) {
    const float center = sqrtf(bandLowHz[i] * bandHighHz[i]);
    const float bandwidth = bandHighHz[i] - bandLowHz[i];
    const float q = center / bandwidth;
    const float omega = 2.0f * pi * center / sampleRateHz;
    const float sine = sinf(omega);
    const float cosine = cosf(omega);
    const float alpha = sine / (2.0f * q);
    const float a0 = 1.0f + alpha;
    filters_[i].b0 = alpha / a0;
    filters_[i].b1 = 0.0f;
    filters_[i].b2 = -alpha / a0;
    filters_[i].a1 = -2.0f * cosine / a0;
    filters_[i].a2 = (1.0f - alpha) / a0;
  }
}

void A0BandAnalysis::resetSignalState() {
  previousInput_ = 0.0f;
  dcBlockerState_ = 0.0f;
  sampleCount_ = 0;
  firstSequence_ = 0;
  lastSequence_ = 0;
  for (uint8_t i = 0; i < bandCount; ++i) {
    filters_[i].x1 = filters_[i].x2 = 0.0f;
    filters_[i].y1 = filters_[i].y2 = 0.0f;
    sumSquares_[i] = 0.0f;
  }
  broadbandSumSquares_ = 0.0f;
}

void A0BandAnalysis::reset() {
  configureFilters();
  sequenceGaps_ = 0;
  timestampGaps_ = 0;
  previousSequence_ = 0;
  previousTimestampUs_ = 0;
  warmupSamples_ = 0;
  resetSignalState();
}

bool A0BandAnalysis::process(uint16_t raw, uint32_t sequence,
                             uint32_t timestampUs, Window& completed) {
  if (previousSequence_ != 0 && sequence != previousSequence_ + 1U) {
    ++sequenceGaps_;
    warmupSamples_ = 0;
    resetSignalState();
  } else if (previousTimestampUs_ != 0 &&
             timestampUs - previousTimestampUs_ > 1000U) {
    ++timestampGaps_;
    warmupSamples_ = 0;
    resetSignalState();
  }
  previousSequence_ = sequence;
  previousTimestampUs_ = timestampUs;

  if (sampleCount_ == 0) firstSequence_ = sequence;
  lastSequence_ = sequence;
  const float input = static_cast<float>(raw);
  const float dcRejected = input - previousInput_ + dcBlockerPole * dcBlockerState_;
  previousInput_ = input;
  dcBlockerState_ = dcRejected;
  broadbandSumSquares_ += dcRejected * dcRejected;
  for (uint8_t i = 0; i < bandCount; ++i) {
    const float value = filters_[i].process(dcRejected);
    sumSquares_[i] += value * value;
  }
  ++sampleCount_;
  if (warmupSamples_ < samplesPerWindow) ++warmupSamples_;
  if (sampleCount_ < samplesPerWindow) return false;

  completed.firstSequence = firstSequence_;
  completed.lastSequence = lastSequence_;
  completed.sampleCount = sampleCount_;
  completed.valid = warmupSamples_ >= samplesPerWindow ? 1U : 0U;
  completed.broadbandRms = sqrtf(broadbandSumSquares_ / sampleCount_);
  for (uint8_t i = 0; i < bandCount; ++i) {
    completed.rms[i] = sqrtf(sumSquares_[i] / sampleCount_);
  }
  resetSignalState();
  return true;
}
