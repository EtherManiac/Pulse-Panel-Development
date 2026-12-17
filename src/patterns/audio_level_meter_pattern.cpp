#include "patterns/audio_level_meter_pattern.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {
// App 1 renderer tuning only. Audio acquisition and normalization use their
// existing constants and are deliberately not coupled to these values.
constexpr float visualGain = 1.0f;
constexpr float visualGamma = 0.85f;
constexpr float channelWeightVariation = 0.30f;
constexpr float channelWeightTransitionSeconds = 0.250f;
constexpr float transientThresholdPerSecond = 0.45f;
constexpr float transientDeadbandPerSecond = 0.15f;
constexpr uint32_t transientRefractoryUs = 250000UL;
constexpr float visualRiseTauSeconds = 0.025f;
constexpr float visualFallTauSeconds = 0.100f;
constexpr float derivativeTauSeconds = 0.060f;
constexpr float derivativeFullScalePerSecond = 3.0f;
constexpr uint8_t paletteStopCount = 5;
constexpr uint8_t paletteCount = 8;
constexpr uint8_t paletteStopPositions[paletteStopCount] = {0, 18, 40, 70, 100};
const CRGB paletteStops[paletteCount][paletteStopCount] = {
    {CRGB(0x18, 0x38, 0xD8), CRGB(0x00, 0xB8, 0xFF), CRGB(0x00, 0xE8, 0x79), CRGB(0xB8, 0xFF, 0x28), CRGB(0xE8, 0xFF, 0xFF)},
    {CRGB(0xC9, 0x00, 0x50), CRGB(0xFF, 0x25, 0x00), CRGB(0xFF, 0x88, 0x00), CRGB(0xFF, 0xE0, 0x00), CRGB(0xFF, 0xF0, 0xB0)},
    {CRGB(0x25, 0x35, 0xFF), CRGB(0x79, 0x30, 0xE8), CRGB(0xE0, 0x00, 0xFF), CRGB(0xFF, 0x39, 0x95), CRGB(0xFF, 0xE2, 0xFF)},
    {CRGB(0x14, 0x28, 0xC8), CRGB(0x00, 0x7C, 0xFF), CRGB(0x00, 0xE5, 0xE5), CRGB(0x9C, 0xFF, 0xEF), CRGB(0xF0, 0xFF, 0xFF)},
    {CRGB(0x54, 0x20, 0xD0), CRGB(0xE0, 0x20, 0xA0), CRGB(0xFF, 0x40, 0x50), CRGB(0xFF, 0x9B, 0x20), CRGB(0xFF, 0xE6, 0xA0)},
    {CRGB(0x00, 0x6B, 0x50), CRGB(0x00, 0xC9, 0x34), CRGB(0x8E, 0xEB, 0x00), CRGB(0xE8, 0xFF, 0x35), CRGB(0xF8, 0xFF, 0xD1)},
    {CRGB(0x9E, 0x16, 0x00), CRGB(0xE6, 0x4C, 0x00), CRGB(0xFF, 0xB0, 0x00), CRGB(0xFF, 0xE2, 0x34), CRGB(0xFF, 0xF8, 0xDC)},
    {CRGB(0x16, 0x38, 0xE8), CRGB(0x00, 0xA8, 0xFF), CRGB(0x98, 0x26, 0xFF), CRGB(0xFF, 0x14, 0x93), CRGB(0xFF, 0xBF, 0xEA)},
};
}

AudioLevelMeterPattern::AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask)
    : analogPin_(analogPin), barMask_(barMask) {}

void AudioLevelMeterPattern::begin(LedPanel& panel, const VisualContext&) {
  diagnosticsEnabled_ = false;
  diagnosticsHeaderPending_ = false;
  diagnosticsHeaderOffset_ = 0;
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  bandAnalysisEnabled_ = false;
  bandTraceEnabled_ = false;
  resetBandDiagnosticState();
  dcEstimate_ = static_cast<float>(A0AudioAcquisition::nativeFullScale) * 0.5f;
  envelope_ = 0.0f;
  displayEnvelope_ = 0.0f;
  peak_ = 64.0f;
  resetEnvelopeCalibration();
  clearTrackNormalization();
  resetVisualMotion();
  lastBeatValue_ = 0.0f;
  lastSampleUs_ = micros();
  lastBeatMs_ = 0;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (barMask_ & (1U << bar)) panel.fillBar(bar, CRGB::Black);
  }
}

bool AudioLevelMeterPattern::update(LedPanel& panel, const VisualContext& context) {
  if (diagnosticsEnabled_ && envelopeTraceEnabled_ &&
      envelopeTraceHeaderPending_) {
    writeEnvelopeTraceHeader();
    if (envelopeTraceHeaderPending_) return false;
  }
  if (diagnosticsEnabled_ && bandAnalysisEnabled_ && bandTraceEnabled_ &&
      bandTraceHeaderPending_) {
    writeBandTraceHeader();
    if (bandTraceHeaderPending_) return false;
  }
  if (diagnosticsEnabled_ && bandAnalysisEnabled_) {
    processBandSamples(context.audio.trackPlaying);
  }
  uint32_t nowUs = micros();
  uint16_t sampleNative = 0;
  float rawRms = 0.0f;
  float compensatedRms = 0.0f;
  float envelope = envelope_;
  float normalized = 0.0f;
  A0AudioAcquisition::Window window;
  bool audioWindowValid = false;

  if (acquisition_.active()) {
    // The timer and ADC callbacks do all acquisition work. The render loop
    // only consumes a completed 20 ms summary; it never calls analogRead().
    const bool hasWindow = acquisition_.consumeWindow(window) &&
                           window.sampleCount != 0;
    if (hasWindow) {
      audioWindowValid = true;
      nowUs = window.lastSampleUs;
      sampleNative = static_cast<uint16_t>(window.sumAdc / window.sampleCount);
      const double mean = static_cast<double>(window.sumAdc) /
                        static_cast<double>(window.sampleCount);
      double variance = static_cast<double>(window.sumAdcSquared) /
                      static_cast<double>(window.sampleCount) - mean * mean;
      if (variance < 0.0) variance = 0.0;
      rawRms = static_cast<float>(sqrt(variance));
      updateVolumeCompensation(context.audio.appliedAttenuation);
      updateNoiseFloor(rawRms, window.lastSampleUs, context.audio.trackPlaying);
      compensatedRms = applyNoiseCompensation(rawRms, context.audio.trackPlaying);
      envelope = updateEnvelope(compensatedRms, window.lastSampleUs);
      const float volumeEnvelope = updateVolumeEnvelope(compensatedRms *
                                                       volumeCompensationFactor_,
                                                       window.lastSampleUs);
      learnTrackReference(volumeEnvelope, window.lastSampleUs,
                        context.audio.trackPlaying);
      normalized = constrain(volumeEnvelope / trackReference_, 0.0f, 1.0f);
      updateAudioDerivative(normalized, window.lastSampleUs, true);
      if (diagnosticsEnabled_) {
        recordAcquisitionWindow(window, rawRms, compensatedRms, envelope,
                              volumeEnvelope, normalized);
      }
      normalizedAudio_ = normalized;
    }
  } else {
    if (nowUs - lastSampleUs_ < 200UL) return false;
    lastSampleUs_ = nowUs;
    // The legacy fallback is 10-bit. Convert explicitly into the native
    // 12-bit diagnostic scale; do not change the global ADC resolution.
    sampleNative = static_cast<uint16_t>(analogRead(analogPin_)) * 4U;
    if (diagnosticsEnabled_) recordSample(sampleNative, nowUs);
    const float sample = static_cast<float>(sampleNative);
    dcEstimate_ += 0.0025f * (sample - dcEstimate_);
    rawRms = fabsf(sample - dcEstimate_);
    updateVolumeCompensation(context.audio.appliedAttenuation);
    updateNoiseFloor(rawRms, nowUs, context.audio.trackPlaying);
    compensatedRms = applyNoiseCompensation(rawRms, context.audio.trackPlaying);
    envelope = updateEnvelope(compensatedRms, nowUs);
    const float volumeEnvelope = updateVolumeEnvelope(
        compensatedRms * volumeCompensationFactor_, nowUs);
    learnTrackReference(volumeEnvelope, nowUs, context.audio.trackPlaying);
    normalized = constrain(volumeEnvelope / trackReference_, 0.0f, 1.0f);
    updateAudioDerivative(normalized, nowUs, true);
    normalizedAudio_ = normalized;
  }

  if (acquisition_.active() && !audioWindowValid && derivativeHasSample_ &&
      nowUs - derivativeLastSampleUs_ > 200000UL) {
    resetVisualMotion();
  }

  if (acquisition_.active()) {
    // RMS is calculated from x - mean(x), so the measured DC bias is removed
    // per window rather than replaced by a hardcoded voltage offset.
    dcEstimate_ += 0.10f * (static_cast<float>(sampleNative) - dcEstimate_);
  }

  // Keep paused-state blanking as a display policy, not as part of signal
  // compensation. Diagnostics continue to expose the real envelope while
  // the normal paused display remains visually quiet.
  if (context.audio.trackPlaying != lastTrackPlaying_) {
    resetVisualMotion();
  }
  lastTrackPlaying_ = context.audio.trackPlaying;
  updateDisplayFromAmplitude(panel, context,
                             context.audio.trackPlaying ? normalizedAudio_ : 0.0f);
  (void)nowUs;
  return false;
}

float AudioLevelMeterPattern::applyNoiseCompensation(float rmsAc,
                                                     bool playbackPlaying) {
  (void)playbackPlaying;
  const float measuredPower = rmsAc * rmsAc;
  const float floorPower = noiseFloorRms_ * noiseFloorRms_;
  return sqrtf(max(0.0f, measuredPower - floorPower));
}

void AudioLevelMeterPattern::resetEnvelopeCalibration() {
  noiseFloorRms_ = 0.0f;
  noiseBaselineInitialized_ = false;
  noiseCalibrationCount_ = 0;
  noiseCalibrationStartUs_ = 0;
  noiseCalibrationLocked_ = false;
  envelopeHasTimestamp_ = false;
  envelopeLastSampleUs_ = 0;
}

void AudioLevelMeterPattern::updateNoiseFloor(float rawRms, uint32_t sampleUs,
                                              bool playbackPlaying) {
  if (playbackPlaying || noiseCalibrationLocked_ ||
      noiseCalibrationCount_ >= noiseCalibrationCapacity) return;
  if (noiseCalibrationStartUs_ == 0) noiseCalibrationStartUs_ = sampleUs;
  // Ignore the first 500 ms so the ADC/filter lifecycle can settle.
  if (sampleUs - noiseCalibrationStartUs_ < 500000UL) return;
  noiseCalibrationRms_[noiseCalibrationCount_++] =
      static_cast<uint16_t>(min(4095.0f, max(0.0f, rawRms)) + 0.5f);
  if (noiseCalibrationCount_ < noiseCalibrationCapacity) return;

  for (uint8_t i = 1; i < noiseCalibrationCount_; ++i) {
    const uint16_t value = noiseCalibrationRms_[i];
    uint8_t j = i;
    while (j > 0 && noiseCalibrationRms_[j - 1] > value) {
      noiseCalibrationRms_[j] = noiseCalibrationRms_[j - 1];
      --j;
    }
    noiseCalibrationRms_[j] = value;
  }
  const uint8_t middle = noiseCalibrationCount_ / 2;
  noiseFloorRms_ = static_cast<float>(
      noiseCalibrationRms_[middle - 1] + noiseCalibrationRms_[middle]) * 0.5f;
  noiseBaselineInitialized_ = true;
  noiseCalibrationLocked_ = true;
}

float AudioLevelMeterPattern::updateEnvelope(float compensatedRms,
                                             uint32_t sampleUs) {
  if (!envelopeHasTimestamp_) {
    envelopeHasTimestamp_ = true;
    envelopeLastSampleUs_ = sampleUs;
    envelope_ = compensatedRms;
    return envelope_;
  }
  const uint32_t elapsedUs = sampleUs - envelopeLastSampleUs_;
  envelopeLastSampleUs_ = sampleUs;
  const float dt = constrain(elapsedUs * 0.000001f, 0.001f, 0.250f);
  const float tau = compensatedRms > envelope_ ? 0.010f : 0.080f;
  const float alpha = 1.0f - expf(-dt / tau);
  envelope_ += alpha * (compensatedRms - envelope_);
  return envelope_;
}

void AudioLevelMeterPattern::updateVolumeCompensation(uint8_t attenuation) {
  attenuation = min<uint8_t>(80U, attenuation);
  if (attenuation == appliedAttenuation_) return;
  appliedAttenuation_ = attenuation;
  const float exponent = (static_cast<float>(attenuation) -
                          normalizationReferenceAttenuation) / 40.0f;
  volumeCompensationFactor_ = constrain(powf(10.0f, exponent),
                                        1.0f / maximumCompensationFactor,
                                        maximumCompensationFactor);
}

float AudioLevelMeterPattern::updateVolumeEnvelope(float compensatedRms,
                                                   uint32_t sampleUs) {
  if (!volumeEnvelopeHasTimestamp_) {
    volumeEnvelopeHasTimestamp_ = true;
    volumeEnvelopeLastSampleUs_ = sampleUs;
    volumeEnvelope_ = compensatedRms;
    return volumeEnvelope_;
  }
  const uint32_t elapsedUs = sampleUs - volumeEnvelopeLastSampleUs_;
  volumeEnvelopeLastSampleUs_ = sampleUs;
  const float dt = constrain(elapsedUs * 0.000001f, 0.001f, 0.250f);
  const float tau = compensatedRms > volumeEnvelope_ ? 0.010f : 0.080f;
  const float alpha = 1.0f - expf(-dt / tau);
  volumeEnvelope_ += alpha * (compensatedRms - volumeEnvelope_);
  return volumeEnvelope_;
}

void AudioLevelMeterPattern::clearTrackNormalization() {
  for (uint8_t& value : normalizationHistory_) value = 0;
  for (uint16_t& value : normalizationHistogram_) value = 0;
  normalizationHistoryCount_ = 0;
  normalizationHistoryIndex_ = 0;
  normalizationDecimation_ = 0;
  normalizationStartUs_ = 0;
  normalizationLastUpdateUs_ = 0;
  trackReference_ = normalizationStartupReference;
  normalizationLearning_ = false;
  normalizationHasReference_ = false;
  volumeEnvelope_ = 0.0f;
  volumeEnvelopeHasTimestamp_ = false;
  volumeEnvelopeLastSampleUs_ = 0;
}

void AudioLevelMeterPattern::learnTrackReference(float volumeEnvelope,
                                                 uint32_t sampleUs,
                                                 bool playbackPlaying) {
  if (!playbackPlaying) return;
  if (normalizationStartUs_ == 0) normalizationStartUs_ = sampleUs;
  if (sampleUs - normalizationStartUs_ < 1500000UL) return;

  const float noiseMargin = max(1.0f, noiseFloorRms_ *
                                      volumeCompensationFactor_ * 1.25f);
  if (volumeEnvelope <= noiseMargin || volumeEnvelope >=
      normalizationMaximumReference) return;

  const uint16_t bounded = static_cast<uint16_t>(min<float>(
      normalizationMaximumReference - 1U, max(0.0f, volumeEnvelope)));
  if (++normalizationDecimation_ < 4U) return;
  normalizationDecimation_ = 0;
  const uint8_t bin = static_cast<uint8_t>(
      (static_cast<uint32_t>(bounded) * normalizationHistogramBins) /
      normalizationMaximumReference);
  if (normalizationHistoryCount_ == normalizationHistorySize) {
    --normalizationHistogram_[normalizationHistory_[normalizationHistoryIndex_]];
  } else {
    ++normalizationHistoryCount_;
  }
  normalizationHistory_[normalizationHistoryIndex_] = bin;
  ++normalizationHistogram_[bin];
  normalizationHistoryIndex_ =
      (normalizationHistoryIndex_ + 1U) % normalizationHistorySize;
  normalizationLearning_ = true;

  if (sampleUs - normalizationLastUpdateUs_ < 1000000UL ||
      normalizationHistoryCount_ < 16U) return;
  normalizationLastUpdateUs_ = sampleUs;
  const uint16_t targetRank = static_cast<uint16_t>(
      (static_cast<uint32_t>(normalizationHistoryCount_) *
           normalizationTargetPercentile + 99U) /
      100U);
  uint16_t cumulative = 0;
  uint8_t percentileBin = normalizationHistogramBins - 1U;
  for (uint8_t i = 0; i < normalizationHistogramBins; ++i) {
    cumulative += normalizationHistogram_[i];
    if (cumulative >= targetRank) {
      percentileBin = i;
      break;
    }
  }
  const float percentile = (static_cast<float>(percentileBin) + 0.5f) *
                           normalizationMaximumReference /
                           normalizationHistogramBins;
  const float targetReference = constrain(
      percentile / normalizationTargetAmplitude,
      static_cast<float>(normalizationStartupReference),
      static_cast<float>(normalizationMaximumReference));
  // A falling reference increases visual gain; allow that to settle faster
  // than a rising reference so quiet tracks recover without making loud-track
  // peaks clip abruptly.
  const float alpha = targetReference < trackReference_ ? 0.25f : 0.02f;
  trackReference_ += alpha * (targetReference - trackReference_);
  normalizationHasReference_ = true;
}

void AudioLevelMeterPattern::updateDisplayFromAmplitude(
    LedPanel& panel, const VisualContext& context, float amplitude) {
  // Renderer-only mapping. This never feeds back into adaptive normalization.
  amplitude = constrain(amplitude, 0.0f, 1.0f);
  targetVisualHeight_ = constrain(powf(amplitude, visualGamma) * visualGain *
                                      LedConfig::ledsPerBar,
                                  0.0f,
                                  static_cast<float>(LedConfig::ledsPerBar));
  if (!visualHasRenderTime_) {
    visualHasRenderTime_ = true;
    lastRenderMs_ = context.nowMs;
  }
  const float dt = constrain((context.nowMs - lastRenderMs_) * 0.001f,
                             0.001f, 0.100f);
  lastRenderMs_ = context.nowMs;
  const float heightTau = targetVisualHeight_ > visualHeight_
                              ? visualRiseTauSeconds
                              : visualFallTauSeconds;
  visualHeight_ += (1.0f - expf(-dt / heightTau)) *
                   (targetVisualHeight_ - visualHeight_);
  const float weightAlpha = 1.0f - expf(-dt / channelWeightTransitionSeconds);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    channelWeights_[bar] += weightAlpha *
                            (targetChannelWeights_[bar] - channelWeights_[bar]);
  }
  float weightSum = 0.0f;
  for (float weight : channelWeights_) weightSum += weight;
  const float weightMean = weightSum / LedConfig::barCount;
  for (float& weight : channelWeights_) weight /= max(0.001f, weightMean);
  redistributeWeightTargets();

  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float desired = targetBarHeights_[bar];
    const float tau = desired > renderedBarHeights_[bar]
                          ? visualRiseTauSeconds
                          : visualFallTauSeconds;
    renderedBarHeights_[bar] += (1.0f - expf(-dt / tau)) *
                                (desired - renderedBarHeights_[bar]);
  }

  if (diagnosticsEnabled_) {
    ++diagnosticsDisplayCount_;
    bool active = amplitude > 0.01f;
    if (active && visualHeight_ >= LedConfig::ledsPerBar - 0.01f) {
      ++diagnosticsSaturatedDisplayCount_;
    }
    if (active && context.audio.trackPlaying) {
      float meanRenderedHeight = 0.0f;
      for (float height : renderedBarHeights_) meanRenderedHeight += height;
      meanRenderedHeight /= LedConfig::barCount;
      ++visualActiveFrames_;
      visualHeightSum_ += static_cast<uint32_t>(meanRenderedHeight * 100.0f + 0.5f);
      ++visualHeightHistogram_[static_cast<uint16_t>(constrain(
          meanRenderedHeight + 0.5f, 0.0f,
          static_cast<float>(LedConfig::ledsPerBar)))];
    } else {
      ++visualExcludedFrames_;
    }
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barMask_ & (1U << bar))) continue;
    const float height = constrain(renderedBarHeights_[bar], 0.0f,
                                   static_cast<float>(LedConfig::ledsPerBar));
    const uint16_t fullPixels = static_cast<uint16_t>(height);
    const uint8_t fractional = static_cast<uint8_t>(
        constrain((height - fullPixels) * 255.0f, 0.0f, 255.0f));
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      CRGB color = CRGB::Black;
      if (position < fullPixels) {
        color = paletteColor(position);
      } else if (position == fullPixels && fractional != 0 &&
                 fullPixels < LedConfig::ledsPerBar) {
        color = paletteColor(position);
        color.nscale8_video(fractional);
      }
      panel.setBarPixel(bar, position, color);
    }
  }
}

void AudioLevelMeterPattern::resetChannelDistribution() {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    channelWeights_[bar] = 1.0f;
    targetChannelWeights_[bar] = 1.0f;
    targetBarHeights_[bar] = 0.0f;
    renderedBarHeights_[bar] = 0.0f;
  }
  lastTransientUs_ = 0;
  redistributionCount_ = 0;
}

void AudioLevelMeterPattern::redistributeWeightTargets() {
  float desired[LedConfig::barCount] = {};
  float remaining = targetVisualHeight_ * LedConfig::barCount;
  bool available[LedConfig::barCount] = {true, true, true, true, true};
  for (uint8_t pass = 0; pass < LedConfig::barCount; ++pass) {
    float availableWeight = 0.0f;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      if (available[bar]) availableWeight += channelWeights_[bar];
    }
    if (availableWeight <= 0.0f || remaining <= 0.0f) break;
    bool clipped = false;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      if (!available[bar]) continue;
      const float share = remaining * channelWeights_[bar] / availableWeight;
      if (share > LedConfig::ledsPerBar) {
        desired[bar] = LedConfig::ledsPerBar;
        remaining -= desired[bar];
        available[bar] = false;
        clipped = true;
      }
    }
    if (!clipped) {
      for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
        if (available[bar]) {
          desired[bar] = remaining * channelWeights_[bar] / availableWeight;
        }
      }
      remaining = 0.0f;
    }
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    targetBarHeights_[bar] = constrain(desired[bar], 0.0f,
                                       static_cast<float>(LedConfig::ledsPerBar));
  }
}

void AudioLevelMeterPattern::resetVisualMotion() {
  derivative_ = 0.0f;
  lastDerivativeInput_ = normalizedAudio_;
  derivativeHasSample_ = false;
  derivativeLastSampleUs_ = 0;
  resetChannelDistribution();
}

void AudioLevelMeterPattern::updateAudioDerivative(float normalized,
                                                   uint32_t sampleUs,
                                                   bool valid) {
  if (!valid) {
    resetVisualMotion();
    return;
  }
  if (derivativeHasSample_ && sampleUs - derivativeLastSampleUs_ >
                                  200000UL) {
    resetVisualMotion();
  }
  if (derivativeHasSample_) {
    const float dt = constrain((sampleUs - derivativeLastSampleUs_) *
                                   0.000001f,
                               0.001f, 0.250f);
    const float slope = (normalized - lastDerivativeInput_) / dt;
    const float alpha = 1.0f - expf(-dt / derivativeTauSeconds);
    derivative_ += alpha * (slope - derivative_);
  }
  lastDerivativeInput_ = normalized;
  derivativeLastSampleUs_ = sampleUs;
  derivativeHasSample_ = true;
  const float magnitude = fabsf(derivative_);
  if (normalized > 0.05f && derivative_ > transientThresholdPerSecond &&
      sampleUs - lastTransientUs_ >= transientRefractoryUs) {
    lastTransientUs_ = sampleUs;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      const float variation = (static_cast<float>(random(2001)) / 1000.0f - 1.0f) *
                              channelWeightVariation;
      targetChannelWeights_[bar] = 1.0f + variation;
    }
    float sum = 0.0f;
    for (float weight : targetChannelWeights_) sum += weight;
    const float mean = sum / LedConfig::barCount;
    for (float& weight : targetChannelWeights_) weight /= mean;
    ++redistributionCount_;
  }
}

void AudioLevelMeterPattern::startDiagnostics() {
  diagnosticsEnabled_ = true;
  resetEnvelopeCalibration();
  envelope_ = 0.0f;
  displayEnvelope_ = 0.0f;
  diagnosticsStartedMs_ = millis();
  diagnosticsStartedUs_ = micros();
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  diagnosticsHeaderPending_ = true;
  diagnosticsHeaderOffset_ = 0;
  envelopeTraceRows_ = 0;
  envelopeTraceDroppedRows_ = 0;
  envelopeTraceHeaderPending_ = envelopeTraceEnabled_;
  bandTraceHeaderPending_ = bandAnalysisEnabled_ && bandTraceEnabled_;
  bandTraceRows_ = 0;
  bandTraceDroppedRows_ = 0;
  bandAnalysis_.reset();
  bandNoiseSampleCount_ = 0;
  bandNoiseLocked_ = false;
  for (float& value : bandNoiseFloor_) value = 0.0f;
  if (bandAnalysisEnabled_) acquisition_.setRawSampleTapEnabled(true);
  resetDiagnosticWindow(diagnosticsStartedMs_);
  writeDiagnosticHeader();
  if (envelopeTraceEnabled_) writeEnvelopeTraceHeader();
}

void AudioLevelMeterPattern::stopDiagnostics() {
  if (!diagnosticsEnabled_) return;
  if (envelopeTraceEnabled_) {
    Serial.print(F("A0_ENV_TRACE_SUMMARY,rows,"));
    Serial.print(envelopeTraceRows_);
    Serial.print(F(",dropped_rows,"));
    Serial.println(envelopeTraceDroppedRows_);
  }
  if (bandTraceEnabled_) {
    Serial.print(F("A0_EQ_TRACE_SUMMARY,rows,"));
    Serial.print(bandTraceRows_);
    Serial.print(F(",dropped_rows,"));
    Serial.print(bandTraceDroppedRows_);
    Serial.print(F(",sample_drops,"));
    Serial.println(acquisition_.rawSampleTapDrops());
  }
  acquisition_.setRawSampleTapEnabled(false);
  diagnosticsEnabled_ = false;
  diagnosticsHeaderPending_ = false;
  diagnosticsHeaderOffset_ = 0;
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  Serial.println(F("A0_DIAG_DISABLED"));
}

void AudioLevelMeterPattern::resetDiagnostics() {
  const uint32_t nowMs = millis();
  diagnosticsStartedMs_ = nowMs;
  diagnosticsStartedUs_ = micros();
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  diagnosticsHeaderPending_ = diagnosticsEnabled_;
  diagnosticsHeaderOffset_ = 0;
  resetDiagnosticWindow(nowMs);
  resetEnvelopeCalibration();
  envelope_ = 0.0f;
  displayEnvelope_ = 0.0f;
  bandAnalysis_.reset();
  bandNoiseSampleCount_ = 0;
  bandNoiseLocked_ = false;
  for (float& value : bandNoiseFloor_) value = 0.0f;
  if (bandAnalysisEnabled_) acquisition_.setRawSampleTapEnabled(true);
  if (diagnosticsEnabled_) writeDiagnosticHeader();
}

bool AudioLevelMeterPattern::diagnosticsEnabled() const {
  return diagnosticsEnabled_;
}

void AudioLevelMeterPattern::recordFrameTiming(uint32_t frameDurationUs) {
  if (!diagnosticsEnabled_) return;
  ++diagnosticsFrameCount_;
  if (frameDurationUs > diagnosticsMaxFrameUs_) {
    diagnosticsMaxFrameUs_ = frameDurationUs;
  }
}

void AudioLevelMeterPattern::setDiagnosticTestContext(uint8_t stage,
                                                      uint8_t attenuation) {
  diagnosticsTestStage_ = stage;
  diagnosticsVolumeAttenuation_ = attenuation;
}

void AudioLevelMeterPattern::setEnvelopeTraceEnabled(bool enabled) {
  envelopeTraceEnabled_ = enabled;
  if (enabled && diagnosticsEnabled_) writeEnvelopeTraceHeader();
  Serial.print(F("A0_ENV_TRACE,"));
  Serial.println(enabled ? F("ON") : F("OFF"));
}

bool AudioLevelMeterPattern::envelopeTraceEnabled() const {
  return envelopeTraceEnabled_;
}

void AudioLevelMeterPattern::setBandAnalysisEnabled(bool enabled) {
  bandAnalysisEnabled_ = enabled;
  bandTraceHeaderPending_ = enabled && bandTraceEnabled_ && diagnosticsEnabled_;
  if (!enabled) {
    acquisition_.setRawSampleTapEnabled(false);
  } else if (diagnosticsEnabled_) {
    bandAnalysis_.reset();
    acquisition_.setRawSampleTapEnabled(true);
  }
  Serial.print(F("A0_EQ_ANALYSIS,"));
  Serial.println(enabled ? F("ON") : F("OFF"));
}

bool AudioLevelMeterPattern::bandAnalysisEnabled() const {
  return bandAnalysisEnabled_;
}

void AudioLevelMeterPattern::setBandTraceEnabled(bool enabled) {
  bandTraceEnabled_ = enabled;
  bandTraceHeaderPending_ = enabled && diagnosticsEnabled_ &&
                            bandAnalysisEnabled_;
  if (bandTraceHeaderPending_) writeBandTraceHeader();
  Serial.print(F("A0_EQ_TRACE,"));
  Serial.println(enabled ? F("ON") : F("OFF"));
}

bool AudioLevelMeterPattern::bandTraceEnabled() const {
  return bandTraceEnabled_;
}

void AudioLevelMeterPattern::reportBandAnalysisStatus() const {
  Serial.print(F("A0_EQ_STATUS,enabled,"));
  Serial.print(bandAnalysisEnabled_ ? 1 : 0);
  Serial.print(F(",trace,"));
  Serial.print(bandTraceEnabled_ ? 1 : 0);
  Serial.print(F(",tap,"));
  Serial.print(acquisition_.rawSampleTapEnabled() ? 1 : 0);
  Serial.print(F(",sample_drops,"));
  Serial.print(acquisition_.rawSampleTapDrops());
  Serial.print(F(",sequence_gaps,"));
  Serial.print(bandAnalysis_.sequenceGaps());
  Serial.print(F(",timestamp_gaps,"));
  Serial.print(bandAnalysis_.timestampGaps());
  Serial.print(F(",windows,"));
  Serial.println(bandWindowCount_);
}

void AudioLevelMeterPattern::setAppliedAttenuation(uint8_t attenuation) {
  updateVolumeCompensation(attenuation);
}

void AudioLevelMeterPattern::resetTrackNormalization() {
  clearTrackNormalization();
  resetVisualMotion();
}

void AudioLevelMeterPattern::initializePalette() {
  if (paletteInitialized_) return;
  paletteIndex_ = static_cast<uint8_t>(random(paletteCount));
  paletteInitialized_ = true;
}

void AudioLevelMeterPattern::selectNewTrackPalette() {
  initializePalette();
  if (paletteCount > 1U) {
    uint8_t next = paletteIndex_;
    while (next == paletteIndex_) next = static_cast<uint8_t>(random(paletteCount));
    paletteIndex_ = next;
  }
}

bool AudioLevelMeterPattern::startAcquisition(uint8_t volumePin,
                                              uint8_t voltagePin) {
  return acquisition_.begin(analogPin_, volumePin, voltagePin);
}

void AudioLevelMeterPattern::stopAcquisition() { acquisition_.stop(); }

bool AudioLevelMeterPattern::acquisitionActive() const {
  return acquisition_.active();
}

bool AudioLevelMeterPattern::volumeSliderReading(uint16_t& reading) const {
  return acquisition_.volumeReading(reading);
}

bool AudioLevelMeterPattern::voltageMonitorReading(uint16_t& reading) const {
  return acquisition_.voltageReading(reading);
}

void AudioLevelMeterPattern::recordSample(uint16_t sample, uint32_t sampleUs) {
  ++diagnosticsAcceptedSamples_;
  diagnosticsMinAdc_ = min(diagnosticsMinAdc_, sample);
  diagnosticsMaxAdc_ = max(diagnosticsMaxAdc_, sample);
  diagnosticsSumAdc_ += sample;
  diagnosticsSumAdcSquared_ += static_cast<uint64_t>(sample) * sample;
  if (sample <= 16U) ++diagnosticsNearLowCount_;
  if (sample >= 4079U) ++diagnosticsNearHighCount_;

  if (diagnosticsHasLastSample_) {
    const uint32_t gapUs = sampleUs - diagnosticsLastSampleUs_;
    diagnosticsGapSumUs_ += gapUs;
    diagnosticsMaxGapUs_ = max(diagnosticsMaxGapUs_, gapUs);
    ++diagnosticsGapCount_;
  }
  diagnosticsLastSampleUs_ = sampleUs;
  diagnosticsHasLastSample_ = true;
}

void AudioLevelMeterPattern::recordAcquisitionWindow(
    const A0AudioAcquisition::Window& window, float rawRms,
    float compensatedRms, float envelope, float volumeEnvelope,
    float normalized) {
  diagnosticsAcceptedSamples_ += window.sampleCount;
  diagnosticsMinAdc_ = min(diagnosticsMinAdc_, window.minAdc);
  diagnosticsMaxAdc_ = max(diagnosticsMaxAdc_, window.maxAdc);
  diagnosticsSumAdc_ += window.sumAdc;
  diagnosticsSumAdcSquared_ += window.sumAdcSquared;
  diagnosticsNearLowCount_ += window.nearLowCount;
  diagnosticsNearHighCount_ += window.nearHighCount;
  diagnosticsSumAbsDistance_ +=
      static_cast<uint64_t>(rawRms + 0.5f) * window.sampleCount;
  if (window.sampleCount > 1) {
    diagnosticsGapSumUs_ += window.lastSampleUs - window.firstSampleUs;
    diagnosticsGapCount_ += window.sampleCount - 1;
  }
  diagnosticsMaxGapUs_ = max(diagnosticsMaxGapUs_, window.maxGapUs);
  diagnosticsCompensatedSum_ += compensatedRms;
  if (diagnosticsEnvelopeWindows_ == 0) {
    diagnosticsEnvelopeMin_ = envelope;
    diagnosticsEnvelopeMax_ = envelope;
  } else {
    diagnosticsEnvelopeMin_ = min(diagnosticsEnvelopeMin_, envelope);
    diagnosticsEnvelopeMax_ = max(diagnosticsEnvelopeMax_, envelope);
  }
  diagnosticsEnvelopeSum_ += envelope;
  diagnosticsVolumeEnvelopeSum_ += volumeEnvelope;
  if (diagnosticsEnvelopeWindows_ == 0) {
    diagnosticsNormalizedMin_ = normalized;
    diagnosticsNormalizedMax_ = normalized;
  } else {
    diagnosticsNormalizedMin_ = min(diagnosticsNormalizedMin_, normalized);
    diagnosticsNormalizedMax_ = max(diagnosticsNormalizedMax_, normalized);
  }
  diagnosticsNormalizedSum_ += normalized;
  ++diagnosticsEnvelopeWindows_;
  if (envelope <= 0.01f) ++diagnosticsEnvelopeZeroWindows_;
  if (normalized <= 0.001f) ++diagnosticsNormalizedZeroWindows_;
  if (diagnosticsHasEnvelopeSequence_ && window.sequence >
      diagnosticsLastEnvelopeSequence_ + 1U) {
    diagnosticsMissingEnvelopeWindows_ +=
        window.sequence - diagnosticsLastEnvelopeSequence_ - 1U;
  }
  diagnosticsLastEnvelopeSequence_ = window.sequence;
  diagnosticsHasEnvelopeSequence_ = true;
  if (envelopeTraceEnabled_) {
    writeEnvelopeTraceLine(window, rawRms, compensatedRms, envelope,
                           volumeEnvelope, normalized);
  }
}

void AudioLevelMeterPattern::recordRuntimeState(uint32_t nowMs,
                                                bool playbackPlaying,
                                                bool playbackPaused,
                                                bool overlayActive) {
  if (!diagnosticsRuntimeInitialized_) {
    diagnosticsLastRuntimeMs_ = nowMs;
    diagnosticsLastPlaying_ = playbackPlaying;
    diagnosticsLastPaused_ = playbackPaused;
    diagnosticsLastOverlay_ = overlayActive;
    diagnosticsRuntimeInitialized_ = true;
    return;
  }

  const uint32_t elapsedMs = nowMs - diagnosticsLastRuntimeMs_;
  if (diagnosticsLastPlaying_) diagnosticsPlayingMs_ += elapsedMs;
  else if (diagnosticsLastPaused_) diagnosticsPausedMs_ += elapsedMs;
  else diagnosticsStoppedMs_ += elapsedMs;
  if (diagnosticsLastOverlay_) diagnosticsOverlayMs_ += elapsedMs;

  diagnosticsLastRuntimeMs_ = nowMs;
  diagnosticsLastPlaying_ = playbackPlaying;
  diagnosticsLastPaused_ = playbackPaused;
  diagnosticsLastOverlay_ = overlayActive;
}

void AudioLevelMeterPattern::resetBandDiagnosticState() {
  bandAnalysis_.reset();
  bandNoiseSampleCount_ = 0;
  bandNoiseLocked_ = false;
  bandWindowCount_ = 0;
  bandValidWindows_ = 0;
  bandRawGapCount_ = 0;
  for (float& value : bandNoiseFloor_) value = 0.0f;
  for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
    for (uint8_t sample = 0; sample < bandNoiseCapacity; ++sample) {
      bandNoiseSamples_[band][sample] = 0;
    }
    bandRawSum_[band] = 0;
    bandCompensatedSum_[band] = 0;
    bandValidCount_[band] = 0;
  }
}

void AudioLevelMeterPattern::processBandSamples(bool playbackPlaying) {
  A0AudioAcquisition::RawSample sample;
  A0BandAnalysis::Window window;
  uint16_t processed = 0;
  while (processed < 160U && acquisition_.consumeRawSample(sample)) {
    ++processed;
    if (!bandAnalysis_.process(sample.value, sample.sequence,
                               sample.timestampUs, window)) {
      continue;
    }
    ++bandWindowCount_;
    const bool calibrating = diagnosticsTestStage_ == 0 && !playbackPlaying &&
                             !bandNoiseLocked_ &&
                             sample.timestampUs - diagnosticsStartedUs_ >= 500000UL;
    if (calibrating && bandNoiseSampleCount_ < bandNoiseCapacity) {
      for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
        bandNoiseSamples_[band][bandNoiseSampleCount_] =
            static_cast<uint16_t>(min(655.0f, max(0.0f, window.rms[band] * 100.0f)) +
                                  0.5f);
      }
      ++bandNoiseSampleCount_;
      if (bandNoiseSampleCount_ == bandNoiseCapacity) {
        for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
          for (uint8_t i = 1; i < bandNoiseCapacity; ++i) {
            const uint16_t value = bandNoiseSamples_[band][i];
            uint8_t j = i;
            while (j > 0 && bandNoiseSamples_[band][j - 1] > value) {
              bandNoiseSamples_[band][j] = bandNoiseSamples_[band][j - 1];
              --j;
            }
            bandNoiseSamples_[band][j] = value;
          }
          const uint8_t middle = bandNoiseCapacity / 2U;
          bandNoiseFloor_[band] =
              static_cast<float>(bandNoiseSamples_[band][middle - 1U] +
                                 bandNoiseSamples_[band][middle]) * 0.5f * 0.01f;
        }
        bandNoiseLocked_ = true;
      }
    }

    uint16_t noise[ A0BandAnalysis::bandCount ] = {};
    uint16_t compensated[ A0BandAnalysis::bandCount ] = {};
    int16_t snr[ A0BandAnalysis::bandCount ] = {};
    uint8_t validMask = 0;
    for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
      noise[band] = static_cast<uint16_t>(min(655.0f, bandNoiseFloor_[band] * 100.0f) + 0.5f);
      const float rawPower = window.rms[band] * window.rms[band];
      const float noisePower = bandNoiseFloor_[band] * bandNoiseFloor_[band];
      const float compensatedPower = max(0.0f, rawPower - noisePower);
      const float compensatedRms = sqrtf(compensatedPower);
      compensated[band] = static_cast<uint16_t>(min(655.0f, compensatedRms * 100.0f) + 0.5f);
      if (bandNoiseLocked_ && noisePower > 0.0001f && compensatedPower > 0.0f) {
        snr[band] = static_cast<int16_t>(constrain(
            100.0f * 10.0f * log10f(compensatedPower / noisePower),
            -327.68f, 327.67f));
        validMask |= static_cast<uint8_t>(1U << band);
      }
      if (window.valid) {
        bandRawSum_[band] += static_cast<uint32_t>(window.rms[band] * 100.0f + 0.5f);
        bandCompensatedSum_[band] += compensated[band];
        if (validMask & (1U << band)) ++bandValidCount_[band];
      }
    }
    if (window.valid) ++bandValidWindows_;
    bandRawGapCount_ = bandAnalysis_.sequenceGaps() + bandAnalysis_.timestampGaps();
    if (bandTraceEnabled_) {
      writeBandTraceLine(window, noise, compensated, snr, validMask);
    }
  }
}

void AudioLevelMeterPattern::writeBandTraceHeader() {
  static const char header[] =
      "A0_EQ_V1_TRACE_CSV,elapsed_ms,band_window_seq,test_stage,attenuation,"
      "sample_count,raw_gap_count,broadband_rms_x100,raw_30_80_x100,"
      "raw_80_160_x100,raw_160_320_x100,raw_320_640_x100,raw_640_1280_x100,"
      "noise_30_80_x100,noise_80_160_x100,noise_160_320_x100,"
      "noise_320_640_x100,noise_640_1280_x100,comp_30_80_x100,"
      "comp_80_160_x100,comp_160_320_x100,comp_320_640_x100,"
      "comp_640_1280_x100,snr_30_80_db_x100,snr_80_160_db_x100,"
      "snr_160_320_db_x100,snr_320_640_db_x100,snr_640_1280_db_x100,valid_mask\n";
  if (!bandTraceEnabled_ || !bandTraceHeaderPending_) return;
  const size_t length = strlen(header);
  if (Serial.availableForWrite() < length) return;
  if (Serial.write(reinterpret_cast<const uint8_t*>(header), length) == length) {
    bandTraceHeaderPending_ = false;
  }
}

void AudioLevelMeterPattern::writeBandTraceLine(
    const A0BandAnalysis::Window& window, const uint16_t* noise,
    const uint16_t* compensated, const int16_t* snr, uint8_t validMask) {
  char row[384];
  const int written = snprintf(
      row, sizeof(row),
      "A0_EQ,%lu,%lu,%u,%u,%u,%lu,%lu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%d,%d,%d,%u\n",
      static_cast<unsigned long>(millis() - diagnosticsStartedMs_),
      static_cast<unsigned long>(bandWindowCount_),
      static_cast<unsigned int>(diagnosticsTestStage_),
      static_cast<unsigned int>(diagnosticsVolumeAttenuation_),
      static_cast<unsigned int>(window.sampleCount),
      static_cast<unsigned long>(bandRawGapCount_),
      static_cast<unsigned long>(window.broadbandRms * 100.0f + 0.5f),
      static_cast<unsigned int>(window.rms[0] * 100.0f + 0.5f),
      static_cast<unsigned int>(window.rms[1] * 100.0f + 0.5f),
      static_cast<unsigned int>(window.rms[2] * 100.0f + 0.5f),
      static_cast<unsigned int>(window.rms[3] * 100.0f + 0.5f),
      static_cast<unsigned int>(window.rms[4] * 100.0f + 0.5f),
      noise[0], noise[1], noise[2], noise[3], noise[4], compensated[0],
      compensated[1], compensated[2], compensated[3], compensated[4], snr[0],
      snr[1], snr[2], snr[3], snr[4], validMask);
  if (written <= 0 || static_cast<size_t>(written) >= sizeof(row) ||
      Serial.availableForWrite() < written ||
      Serial.write(reinterpret_cast<const uint8_t*>(row), written) != written) {
    ++bandTraceDroppedRows_;
  } else {
    ++bandTraceRows_;
  }
}

void AudioLevelMeterPattern::reportBandSummary(uint32_t elapsedMs) {
  if (bandWindowCount_ == 0) return;
  Serial.print(F("A0_EQ_V1_SUMMARY,"));
  Serial.print(elapsedMs);
  Serial.print(F(","));
  Serial.print(diagnosticsTestStage_);
  Serial.print(F(","));
  Serial.print(diagnosticsVolumeAttenuation_);
  Serial.print(F(","));
  Serial.print(bandWindowCount_);
  Serial.print(F(","));
  Serial.print(bandValidWindows_);
  Serial.print(F(","));
  Serial.print(bandRawGapCount_ + acquisition_.rawSampleTapDrops());
  for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
    Serial.print(F(","));
    Serial.print(bandWindowCount_ == 0 ? 0 : bandRawSum_[band] / bandWindowCount_);
  }
  for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
    Serial.print(F(","));
    Serial.print(static_cast<uint32_t>(bandNoiseFloor_[band] * 100.0f + 0.5f));
  }
  for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
    Serial.print(F(","));
    Serial.print(bandWindowCount_ == 0 ? 0 : bandCompensatedSum_[band] / bandWindowCount_);
  }
  Serial.println();
}

void AudioLevelMeterPattern::reportVisualSummary(uint32_t elapsedMs) {
  uint32_t p50 = 0;
  uint32_t p80 = 0;
  uint32_t p95 = 0;
  if (visualActiveFrames_ != 0) {
    const uint32_t ranks[] = {
        (visualActiveFrames_ + 1U) / 2U,
        (visualActiveFrames_ * 80U + 99U) / 100U,
        (visualActiveFrames_ * 95U + 99U) / 100U};
    uint32_t cumulative = 0;
    uint8_t rankIndex = 0;
    for (uint16_t height = 0; height <= LedConfig::ledsPerBar; ++height) {
      cumulative += visualHeightHistogram_[height];
      while (rankIndex < 3U && cumulative >= ranks[rankIndex]) {
        if (rankIndex == 0) p50 = height;
        else if (rankIndex == 1) p80 = height;
        else p95 = height;
        ++rankIndex;
      }
      if (rankIndex == 3U) break;
    }
  }
  const uint32_t meanHeight = visualActiveFrames_ == 0
                                  ? 0
                                  : static_cast<uint32_t>(
                                        visualHeightSum_ / visualActiveFrames_);
  const uint32_t fullPermille = visualActiveFrames_ == 0
                                    ? 0
                                    : static_cast<uint32_t>(
                                          (static_cast<uint64_t>(
                                               visualHeightHistogram_[LedConfig::ledsPerBar]) *
                                           1000ULL) /
                                          visualActiveFrames_);
  char row[640];
  const int written = snprintf(
      row, sizeof(row),
      "A0_VIS,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu\n",
      static_cast<unsigned long>(elapsedMs),
      static_cast<unsigned long>(visualActiveFrames_),
      static_cast<unsigned long>(visualExcludedFrames_),
      static_cast<unsigned long>(meanHeight),
      static_cast<unsigned long>(p50), static_cast<unsigned long>(p80),
      static_cast<unsigned long>(p95), static_cast<unsigned long>(fullPermille),
      static_cast<unsigned long>(trackReference_ + 0.5f),
      static_cast<unsigned long>(appliedAttenuation_),
      static_cast<unsigned long>(visualGain * 1000.0f + 0.5f),
      static_cast<unsigned long>(visualGamma * 1000.0f + 0.5f),
      static_cast<unsigned long>(targetBarHeights_[0] * 100.0f + 0.5f),
      static_cast<unsigned long>(targetBarHeights_[1] * 100.0f + 0.5f),
      static_cast<unsigned long>(targetBarHeights_[2] * 100.0f + 0.5f),
      static_cast<unsigned long>(targetBarHeights_[3] * 100.0f + 0.5f),
      static_cast<unsigned long>(targetBarHeights_[4] * 100.0f + 0.5f),
      static_cast<unsigned long>(renderedBarHeights_[0] * 100.0f + 0.5f),
      static_cast<unsigned long>(renderedBarHeights_[1] * 100.0f + 0.5f),
      static_cast<unsigned long>(renderedBarHeights_[2] * 100.0f + 0.5f),
      static_cast<unsigned long>(renderedBarHeights_[3] * 100.0f + 0.5f),
      static_cast<unsigned long>(renderedBarHeights_[4] * 100.0f + 0.5f),
      static_cast<unsigned long>(channelWeights_[0] * 1000.0f + 0.5f),
      static_cast<unsigned long>(channelWeights_[1] * 1000.0f + 0.5f),
      static_cast<unsigned long>(channelWeights_[2] * 1000.0f + 0.5f),
      static_cast<unsigned long>(channelWeights_[3] * 1000.0f + 0.5f),
      static_cast<unsigned long>(channelWeights_[4] * 1000.0f + 0.5f),
      static_cast<unsigned long>(redistributionCount_));
  if (written <= 0 || static_cast<size_t>(written) >= sizeof(row) ||
      !writeDiagnosticLine(row)) {
    ++diagnosticsDroppedRows_;
  }
}

void AudioLevelMeterPattern::resetDiagnosticWindow(uint32_t nowMs) {
  diagnosticsWindowStartedMs_ = nowMs;
  diagnosticsAcquisitionStartSamples_ = acquisition_.totalSamples();
  diagnosticsAcceptedSamples_ = 0;
  diagnosticsGapCount_ = 0;
  diagnosticsGapSumUs_ = 0;
  diagnosticsMaxGapUs_ = 0;
  diagnosticsMinAdc_ = A0AudioAcquisition::nativeFullScale;
  diagnosticsMaxAdc_ = 0;
  diagnosticsSumAdc_ = 0;
  diagnosticsSumAdcSquared_ = 0;
  diagnosticsSumAbsDistance_ = 0;
  diagnosticsNearLowCount_ = 0;
  diagnosticsNearHighCount_ = 0;
  diagnosticsSaturatedCount_ = 0;
  diagnosticsDisplayCount_ = 0;
  diagnosticsSaturatedDisplayCount_ = 0;
  diagnosticsTransientCount_ = 0;
  diagnosticsFrameCount_ = 0;
  diagnosticsMaxFrameUs_ = 0;
  diagnosticsPlayingMs_ = 0;
  diagnosticsPausedMs_ = 0;
  diagnosticsStoppedMs_ = 0;
  diagnosticsOverlayMs_ = 0;
  diagnosticsRuntimeInitialized_ = false;
  diagnosticsCompensatedSum_ = 0.0f;
  diagnosticsVolumeEnvelopeSum_ = 0.0f;
  diagnosticsNormalizedSum_ = 0.0f;
  diagnosticsNormalizedMin_ = 0.0f;
  diagnosticsNormalizedMax_ = 0.0f;
  diagnosticsEnvelopeSum_ = 0.0f;
  diagnosticsEnvelopeMin_ = 0.0f;
  diagnosticsEnvelopeMax_ = 0.0f;
  diagnosticsEnvelopeWindows_ = 0;
  diagnosticsEnvelopeZeroWindows_ = 0;
  diagnosticsNormalizedZeroWindows_ = 0;
  diagnosticsMissingEnvelopeWindows_ = 0;
  diagnosticsLastEnvelopeSequence_ = 0;
  diagnosticsHasEnvelopeSequence_ = false;
  visualActiveFrames_ = 0;
  visualExcludedFrames_ = 0;
  visualHeightSum_ = 0;
  for (uint16_t& value : visualHeightHistogram_) value = 0;
  bandWindowCount_ = 0;
  bandValidWindows_ = 0;
  bandRawGapCount_ = 0;
  for (uint8_t band = 0; band < A0BandAnalysis::bandCount; ++band) {
    bandRawSum_[band] = 0;
    bandCompensatedSum_[band] = 0;
    bandValidCount_[band] = 0;
  }
}

bool AudioLevelMeterPattern::writeDiagnosticLine(const char* line) {
  const size_t length = strlen(line);
  return Serial.write(reinterpret_cast<const uint8_t*>(line), length) == length;
}

void AudioLevelMeterPattern::writeEnvelopeTraceHeader() {
  static const char header[] =
      "A0_ENV_CSV,elapsed_ms,window_seq,test_stage,volume_attenuation,"
      "sample_count,raw_adc_min,raw_adc_max,raw_adc_mean,raw_rms,"
      "noise_floor_rms_x100,compensated_rms_x100,envelope_x100,"
      "volume_envelope_x100,track_reference,normalized_x1000,valid,"
      "learning_state\n";
  if (!envelopeTraceEnabled_ || !envelopeTraceHeaderPending_) return;
  const size_t length = strlen(header);
  if (Serial.availableForWrite() < length) return;
  if (Serial.write(reinterpret_cast<const uint8_t*>(header), length) == length) {
    envelopeTraceHeaderPending_ = false;
  }
}

void AudioLevelMeterPattern::writeEnvelopeTraceLine(
    const A0AudioAcquisition::Window& window, float rawRms,
    float compensatedRms, float envelope, float volumeEnvelope,
    float normalized) {
  char row[256];
  const char* learning = normalizationHasReference_ ? "tracking" :
      (normalizationLearning_ ? "learning" : "warmup");
  const int written = snprintf(
      row, sizeof(row),
      "A0_ENV,%lu,%lu,%u,%u,%lu,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,1,%s\n",
      static_cast<unsigned long>((window.lastSampleUs - diagnosticsStartedUs_) /
                                 1000UL),
      static_cast<unsigned long>(window.sequence),
      static_cast<unsigned int>(diagnosticsTestStage_),
      static_cast<unsigned int>(diagnosticsVolumeAttenuation_),
      static_cast<unsigned long>(window.sampleCount),
      static_cast<unsigned int>(window.minAdc),
      static_cast<unsigned int>(window.maxAdc),
      static_cast<unsigned long>(window.sampleCount == 0 ? 0.0f :
          static_cast<float>(window.sumAdc) / window.sampleCount + 0.5f),
      static_cast<unsigned long>(rawRms * 100.0f + 0.5f),
      static_cast<unsigned long>(noiseFloorRms_ * 100.0f + 0.5f),
      static_cast<unsigned long>(compensatedRms * 100.0f + 0.5f),
      static_cast<unsigned long>(envelope * 100.0f + 0.5f),
      static_cast<unsigned long>(volumeEnvelope * 100.0f + 0.5f),
      static_cast<unsigned long>(trackReference_ + 0.5f),
      static_cast<unsigned long>(normalized * 1000.0f + 0.5f),
      learning);
  if (written <= 0 || static_cast<size_t>(written) >= sizeof(row) ||
      Serial.availableForWrite() < written ||
      Serial.write(reinterpret_cast<const uint8_t*>(row), written) != written) {
    ++envelopeTraceDroppedRows_;
    return;
  }
  ++envelopeTraceRows_;
}

void AudioLevelMeterPattern::writeDiagnosticHeader() {
  static const char header[] =
      "A0_DIAG_CSV,elapsed_ms,window_ms,accepted_samples,sample_rate_hz,"
      "mean_gap_us,max_gap_us,min_adc,max_adc,mean_adc,peak_to_peak_adc,"
      "rms_ac_counts,mean_abs_or_rms_proxy,near_low_count_native_0_16,"
      "near_high_count_native_4079_4095,dc_estimate_x100,envelope_x100,"
      "adaptive_peak_x100,normalized_level_x1000,display_level_x1000,"
      "display_saturated_permille,transient_detections,playing_permille,"
      "paused_permille,stopped_permille,overlay_permille,led_frames,"
      "max_frame_update_us,dropped_summary_rows,test_stage,"
      "volume_attenuation,noise_floor_rms,compensated_rms_mean,"
      "envelope_min,envelope_max,envelope_mean,envelope_current,"
      "envelope_zero_permille,valid_envelope_windows,missing_envelope_windows,"
      "actual_attenuation,volume_compensation_x1000,volume_envelope_mean_x100,"
      "track_reference,normalization_gain_x1000,normalized_min_x1000,"
      "normalized_max_x1000,normalized_mean_x1000,normalized_current_x1000,"
      "normalization_learning,normalized_zero_permille\n"
      "A0_ACQ_CSV,elapsed_ms,target_hz,native_bits,native_full_scale,"
      "total_samples,timer_ticks,"
      "dropped_timer_ticks,published_windows,incomplete_windows,"
      "dropped_windows,max_gap_us,volume_ready,voltage_ready,"
      "last_audio_native,last_volume_native,last_voltage_native,"
      "scan_read_errors,display_updates,display_saturated_updates\n"
      "A0_EQ_V1_SUMMARY_CSV,elapsed_ms,test_stage,attenuation,band_windows,"
      "valid_windows,gaps,raw_30_80_x100,raw_80_160_x100,raw_160_320_x100,"
      "raw_320_640_x100,raw_640_1280_x100,noise_30_80_x100,"
      "noise_80_160_x100,noise_160_320_x100,noise_320_640_x100,"
      "noise_640_1280_x100,comp_30_80_x100,comp_80_160_x100,"
      "comp_160_320_x100,comp_320_640_x100,comp_640_1280_x100\n"
      "A0_VIS_CSV,elapsed_ms,active_frames,excluded_frames,mean_height_x100,"
      "p50_height,p80_height,p95_height,full_height_permille,track_reference,"
      "actual_attenuation,effective_gain_x1000,gamma_x1000,target_bar0_x100,"
      "target_bar1_x100,target_bar2_x100,target_bar3_x100,target_bar4_x100,"
      "rendered_bar0_x100,rendered_bar1_x100,rendered_bar2_x100,"
      "rendered_bar3_x100,rendered_bar4_x100,weight0_x1000,weight1_x1000,"
      "weight2_x1000,weight3_x1000,weight4_x1000,redistribution_count\n";
  if (!diagnosticsHeaderPending_) return;
  const size_t length = strlen(header);
  if (diagnosticsHeaderOffset_ >= length) {
    diagnosticsHeaderPending_ = false;
    return;
  }
  const size_t remaining = length - diagnosticsHeaderOffset_;
  const size_t written = Serial.write(
      reinterpret_cast<const uint8_t*>(header) + diagnosticsHeaderOffset_,
      remaining);
  diagnosticsHeaderOffset_ += written;
  if (diagnosticsHeaderOffset_ >= length) diagnosticsHeaderPending_ = false;
}

void AudioLevelMeterPattern::reportDiagnostics(uint32_t nowMs,
                                               bool playbackPlaying,
                                               bool playbackPaused,
                                               bool overlayActive) {
  if (!diagnosticsEnabled_) return;
  recordRuntimeState(nowMs, playbackPlaying, playbackPaused, overlayActive);
  if (diagnosticsHeaderPending_) {
    writeDiagnosticHeader();
    if (diagnosticsHeaderPending_) return;
    resetDiagnosticWindow(nowMs);
    return;
  }

  const uint32_t windowMs = nowMs - diagnosticsWindowStartedMs_;
  if (windowMs < 1000U) return;

  const uint32_t sampleCount = diagnosticsAcceptedSamples_;
  const uint32_t meanGapUs = diagnosticsGapCount_ == 0
      ? 0
      : static_cast<uint32_t>(diagnosticsGapSumUs_ /
                              diagnosticsGapCount_);
  const uint32_t acquisitionSamples = acquisition_.totalSamples();
  const uint32_t acquisitionStartSamples = diagnosticsAcquisitionStartSamples_;
  const uint32_t acquisitionDelta = acquisitionSamples >= acquisitionStartSamples
      ? acquisitionSamples - acquisitionStartSamples
      : 0;
  const uint32_t sampleRateHz = acquisition_.active()
      ? static_cast<uint32_t>((static_cast<uint64_t>(acquisitionDelta) *
                               1000ULL) / windowMs)
      : static_cast<uint32_t>((static_cast<uint64_t>(sampleCount) *
                               1000ULL) / windowMs);
  const uint32_t meanAdc = sampleCount == 0
      ? 0
      : static_cast<uint32_t>(diagnosticsSumAdc_ / sampleCount);
  const uint32_t peakToPeak = sampleCount == 0
      ? 0
      : diagnosticsMaxAdc_ - diagnosticsMinAdc_;
  double variance = 0.0;
  if (sampleCount != 0) {
    const double mean = static_cast<double>(diagnosticsSumAdc_) / sampleCount;
    variance = static_cast<double>(diagnosticsSumAdcSquared_) / sampleCount -
               mean * mean;
    if (variance < 0.0) variance = 0.0;
  }
  const uint32_t rmsAc = static_cast<uint32_t>(sqrt(variance) + 0.5);
  const uint32_t meanAbsFromDc = sampleCount == 0
      ? 0
      : static_cast<uint32_t>(diagnosticsSumAbsDistance_ / sampleCount);
  const float compensatedMean = diagnosticsEnvelopeWindows_ == 0
      ? 0.0f
      : diagnosticsCompensatedSum_ / diagnosticsEnvelopeWindows_;
  const float envelopeMean = diagnosticsEnvelopeWindows_ == 0
      ? 0.0f
      : diagnosticsEnvelopeSum_ / diagnosticsEnvelopeWindows_;
  const float volumeEnvelopeMean = diagnosticsEnvelopeWindows_ == 0
      ? 0.0f
      : diagnosticsVolumeEnvelopeSum_ / diagnosticsEnvelopeWindows_;
  const float normalizedMean = diagnosticsEnvelopeWindows_ == 0
      ? 0.0f
      : diagnosticsNormalizedSum_ / diagnosticsEnvelopeWindows_;
  const uint32_t envelopeZeroPermille = diagnosticsEnvelopeWindows_ == 0
      ? 0
      : static_cast<uint32_t>((static_cast<uint64_t>(
          diagnosticsEnvelopeZeroWindows_) * 1000ULL) /
          diagnosticsEnvelopeWindows_);
  const uint32_t normalizedZeroPermille = diagnosticsEnvelopeWindows_ == 0
      ? 0
      : static_cast<uint32_t>((static_cast<uint64_t>(
          diagnosticsNormalizedZeroWindows_) * 1000ULL) /
          diagnosticsEnvelopeWindows_);
  const float currentNormalized = constrain(displayEnvelope_, 0.0f, 1.0f);
  const float currentDisplay = constrain(currentNormalized, 0.0f, 1.0f);
  const uint32_t saturatedPermille = diagnosticsDisplayCount_ == 0
      ? 0
      : static_cast<uint32_t>((static_cast<uint64_t>(
          diagnosticsSaturatedDisplayCount_) * 1000ULL) /
          diagnosticsDisplayCount_);
  const uint32_t playingPermille = static_cast<uint32_t>(
      min<uint32_t>(1000U, (static_cast<uint64_t>(diagnosticsPlayingMs_) *
                             1000ULL) / windowMs));
  const uint32_t pausedPermille = static_cast<uint32_t>(
      min<uint32_t>(1000U, (static_cast<uint64_t>(diagnosticsPausedMs_) *
                             1000ULL) / windowMs));
  const uint32_t stoppedPermille = static_cast<uint32_t>(
      min<uint32_t>(1000U, (static_cast<uint64_t>(diagnosticsStoppedMs_) *
                             1000ULL) / windowMs));
  const uint32_t overlayPermille = static_cast<uint32_t>(
      min<uint32_t>(1000U, (static_cast<uint64_t>(diagnosticsOverlayMs_) *
                             1000ULL) / windowMs));

  char row[768];
  const int written = snprintf(
      row, sizeof(row),
      "A0_DIAG,%lu,%lu,%lu,%lu,%lu,%lu,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,"
      "%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%u,"
      "%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,"
      "%lu,%lu,%lu,%lu\n",
      static_cast<unsigned long>(nowMs - diagnosticsStartedMs_),
      static_cast<unsigned long>(windowMs),
      static_cast<unsigned long>(sampleCount),
      static_cast<unsigned long>(sampleRateHz),
      static_cast<unsigned long>(meanGapUs),
      static_cast<unsigned long>(diagnosticsMaxGapUs_),
      static_cast<unsigned int>(sampleCount == 0 ? 0 : diagnosticsMinAdc_),
      static_cast<unsigned int>(sampleCount == 0 ? 0 : diagnosticsMaxAdc_),
      static_cast<unsigned long>(meanAdc),
      static_cast<unsigned long>(peakToPeak),
      static_cast<unsigned long>(rmsAc),
      static_cast<unsigned long>(meanAbsFromDc),
      static_cast<unsigned long>(diagnosticsNearLowCount_),
      static_cast<unsigned long>(diagnosticsNearHighCount_),
      static_cast<unsigned long>(dcEstimate_ * 100.0f + 0.5f),
      static_cast<unsigned long>(envelope_ * 100.0f + 0.5f),
      static_cast<unsigned long>(peak_ * 100.0f + 0.5f),
      static_cast<unsigned long>(currentNormalized * 1000.0f + 0.5f),
      static_cast<unsigned long>(currentDisplay * 1000.0f + 0.5f),
      static_cast<unsigned long>(saturatedPermille),
      static_cast<unsigned long>(diagnosticsTransientCount_),
      static_cast<unsigned long>(playingPermille),
      static_cast<unsigned long>(pausedPermille),
      static_cast<unsigned long>(stoppedPermille),
      static_cast<unsigned long>(overlayPermille),
      static_cast<unsigned long>(diagnosticsFrameCount_),
      static_cast<unsigned long>(diagnosticsMaxFrameUs_),
      static_cast<unsigned long>(diagnosticsDroppedRows_),
      static_cast<unsigned int>(diagnosticsTestStage_),
      static_cast<unsigned int>(diagnosticsVolumeAttenuation_),
      static_cast<unsigned long>(noiseFloorRms_ * 100.0f + 0.5f),
      static_cast<unsigned long>(compensatedMean * 100.0f + 0.5f),
      static_cast<unsigned long>((diagnosticsEnvelopeWindows_ == 0 ? 0.0f : diagnosticsEnvelopeMin_) * 100.0f + 0.5f),
      static_cast<unsigned long>(diagnosticsEnvelopeMax_ * 100.0f + 0.5f),
      static_cast<unsigned long>(envelopeMean * 100.0f + 0.5f),
      static_cast<unsigned long>(envelope_ * 100.0f + 0.5f),
      static_cast<unsigned long>(envelopeZeroPermille),
      static_cast<unsigned long>(diagnosticsEnvelopeWindows_),
      static_cast<unsigned long>(diagnosticsMissingEnvelopeWindows_),
      static_cast<unsigned long>(appliedAttenuation_),
      static_cast<unsigned long>(volumeCompensationFactor_ * 1000.0f + 0.5f),
      static_cast<unsigned long>(volumeEnvelopeMean * 100.0f + 0.5f),
      static_cast<unsigned long>(trackReference_ + 0.5f),
      static_cast<unsigned long>((1000.0f / max(1.0f, trackReference_)) + 0.5f),
      static_cast<unsigned long>((diagnosticsEnvelopeWindows_ == 0 ? 0.0f : diagnosticsNormalizedMin_) * 1000.0f + 0.5f),
      static_cast<unsigned long>(diagnosticsNormalizedMax_ * 1000.0f + 0.5f),
      static_cast<unsigned long>(normalizedMean * 1000.0f + 0.5f),
      static_cast<unsigned long>(constrain(displayEnvelope_, 0.0f, 1.0f) * 1000.0f + 0.5f),
      static_cast<unsigned long>(normalizationLearning_ ? 1U : 0U),
      static_cast<unsigned long>(normalizedZeroPermille));
  if (written <= 0 || static_cast<size_t>(written) >= sizeof(row) ||
      !writeDiagnosticLine(row)) {
    ++diagnosticsDroppedRows_;
  }

  uint16_t volumeReading = 0;
  uint16_t voltageReading = 0;
  const int acquisitionWritten = snprintf(
      row, sizeof(row),
      "A0_ACQ,%lu,%u,%u,%u,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%u,%u,%u,%u,%lu,%lu\n",
      static_cast<unsigned long>(nowMs - diagnosticsStartedMs_),
      static_cast<unsigned int>(A0AudioAcquisition::targetSampleRateHz),
      static_cast<unsigned int>(A0AudioAcquisition::nativeResolutionBits),
      static_cast<unsigned int>(A0AudioAcquisition::nativeFullScale),
      static_cast<unsigned long>(acquisition_.totalSamples()),
      static_cast<unsigned long>(acquisition_.timerTicks()),
      static_cast<unsigned long>(acquisition_.droppedTimerTicks()),
      static_cast<unsigned long>(acquisition_.publishedWindows()),
      static_cast<unsigned long>(acquisition_.incompleteWindows()),
      static_cast<unsigned long>(acquisition_.droppedWindows()),
      static_cast<unsigned long>(acquisition_.maximumGapUs()),
      static_cast<unsigned int>(acquisition_.volumeReading(volumeReading)),
      static_cast<unsigned int>(acquisition_.voltageReading(voltageReading)),
      static_cast<unsigned int>(acquisition_.latestAudioNative()),
      static_cast<unsigned int>(acquisition_.latestVolumeNative()),
      static_cast<unsigned int>(acquisition_.latestVoltageNative()),
      static_cast<unsigned long>(acquisition_.scanReadErrors()),
      static_cast<unsigned long>(diagnosticsDisplayCount_),
      static_cast<unsigned long>(diagnosticsSaturatedDisplayCount_));
  if (acquisitionWritten <= 0 ||
      static_cast<size_t>(acquisitionWritten) >= sizeof(row) ||
      !writeDiagnosticLine(row)) {
    ++diagnosticsDroppedRows_;
  }
  if (bandAnalysisEnabled_) reportBandSummary(windowMs);
  reportVisualSummary(windowMs);
  resetDiagnosticWindow(nowMs);
}

void AudioLevelMeterPattern::reportAcquisitionStatus(uint32_t nowMs) const {
  uint16_t volumeReading = 0;
  uint16_t voltageReading = 0;
  Serial.print(F("A0_ACQ_STATUS,"));
  Serial.print(nowMs);
  Serial.print(F(",active,"));
  Serial.print(acquisition_.active() ? 1 : 0);
  Serial.print(F(",initialized,"));
  Serial.print(acquisition_.initialized() ? 1 : 0);
  Serial.print(F(",target_hz,"));
  Serial.print(A0AudioAcquisition::targetSampleRateHz);
  Serial.print(F(",samples,"));
  Serial.print(acquisition_.totalSamples());
  Serial.print(F(",max_gap_us,"));
  Serial.print(acquisition_.maximumGapUs());
  Serial.print(F(",windows,"));
  Serial.print(acquisition_.publishedWindows());
  Serial.print(F(",incomplete,"));
  Serial.print(acquisition_.incompleteWindows());
  Serial.print(F(",dropped_windows,"));
  Serial.print(acquisition_.droppedWindows());
  Serial.print(F(",dropped_ticks,"));
  Serial.print(acquisition_.droppedTimerTicks());
  Serial.print(F(",scan_read_errors,"));
  Serial.print(acquisition_.scanReadErrors());
  Serial.print(F(",audio_native,"));
  Serial.print(acquisition_.latestAudioNative());
  Serial.print(F(",volume_native,"));
  Serial.print(acquisition_.latestVolumeNative());
  Serial.print(F(",voltage_native,"));
  Serial.print(acquisition_.latestVoltageNative());
  Serial.print(F(",volume_ready,"));
  Serial.print(acquisition_.volumeReading(volumeReading) ? 1 : 0);
  Serial.print(F(",voltage_ready,"));
  Serial.println(acquisition_.voltageReading(voltageReading) ? 1 : 0);
}

CRGB AudioLevelMeterPattern::colorForHeight(uint16_t position) const {
  if (position < 16) return CRGB(0, 255, 0);
  if (position < 30) return CRGB(255, 160, 0);
  if (position < 42) return CRGB(255, 0, 0);
  if (position < 52) return CRGB(140, 0, 255);
  return CRGB(255, 0, 255);
}

CRGB AudioLevelMeterPattern::paletteColor(uint16_t position) const {
  const uint16_t bounded = min<uint16_t>(LedConfig::ledsPerBar - 1U, position);
  const uint16_t percent = static_cast<uint16_t>(
      static_cast<uint32_t>(bounded) * 100U /
      (LedConfig::ledsPerBar - 1U));
  uint8_t stop = 0;
  while (stop + 1U < paletteStopCount - 1U &&
         percent > paletteStopPositions[stop + 1U]) ++stop;
  const uint8_t startPercent = paletteStopPositions[stop];
  const uint8_t endPercent = paletteStopPositions[stop + 1U];
  const uint8_t fraction = static_cast<uint8_t>(
      (static_cast<uint16_t>(percent - startPercent) * 255U) /
      (endPercent - startPercent));
  const CRGB& first = paletteStops[paletteIndex_ % paletteCount][stop];
  const CRGB& second = paletteStops[paletteIndex_ % paletteCount][stop + 1U];
  return CRGB(static_cast<uint8_t>(first.r +
                                   ((static_cast<int16_t>(second.r) - first.r) *
                                    fraction) / 255),
              static_cast<uint8_t>(first.g +
                                   ((static_cast<int16_t>(second.g) - first.g) *
                                    fraction) / 255),
              static_cast<uint8_t>(first.b +
                                   ((static_cast<int16_t>(second.b) - first.b) *
                                    fraction) / 255));
}
