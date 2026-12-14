#include "patterns/audio_level_meter_pattern.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

AudioLevelMeterPattern::AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask)
    : analogPin_(analogPin), barMask_(barMask) {}

void AudioLevelMeterPattern::begin(LedPanel& panel, const VisualContext&) {
  diagnosticsEnabled_ = false;
  diagnosticsHeaderPending_ = false;
  diagnosticsHeaderOffset_ = 0;
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  dcEstimate_ = static_cast<float>(A0AudioAcquisition::nativeFullScale) * 0.5f;
  envelope_ = 0.0f;
  peak_ = 64.0f;
  noisePower_ = 0.0f;
  noiseFloorRms_ = 0.0f;
  noiseBaselineInitialized_ = false;
  lastBeatValue_ = 0.0f;
  lastSampleUs_ = micros();
  lastBeatMs_ = 0;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    maximumHeight_[bar] = LedConfig::ledsPerBar;
    if (barMask_ & (1U << bar)) panel.fillBar(bar, CRGB::Black);
  }
}

bool AudioLevelMeterPattern::update(LedPanel& panel, const VisualContext& context) {
  uint32_t nowUs = micros();
  uint16_t sampleNative = 0;
  float rmsAc = 0.0f;
  A0AudioAcquisition::Window window;

  if (acquisition_.active()) {
    // The timer and ADC callbacks do all acquisition work. The render loop
    // only consumes a completed 20 ms summary; it never calls analogRead().
    if (!acquisition_.consumeWindow(window) || window.sampleCount == 0) {
      return false;
    }
    nowUs = window.lastSampleUs;
    sampleNative = static_cast<uint16_t>(window.sumAdc / window.sampleCount);
    const double mean = static_cast<double>(window.sumAdc) /
                        static_cast<double>(window.sampleCount);
    double variance = static_cast<double>(window.sumAdcSquared) /
                      static_cast<double>(window.sampleCount) - mean * mean;
    if (variance < 0.0) variance = 0.0;
    rmsAc = static_cast<float>(sqrt(variance));
    if (diagnosticsEnabled_) {
      recordAcquisitionWindow(window, static_cast<uint32_t>(rmsAc + 0.5f));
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
    rmsAc = fabsf(sample - dcEstimate_);
  }

  if (acquisition_.active()) {
    // RMS is calculated from x - mean(x), so the measured DC bias is removed
    // per window rather than replaced by a hardcoded voltage offset.
    dcEstimate_ += 0.10f * (static_cast<float>(sampleNative) - dcEstimate_);
  }

  const float amplitude = applyNoiseCompensation(
      rmsAc, context.audio.trackPlaying);
  updateDisplayFromAmplitude(panel, context, amplitude);
  (void)nowUs;
  return false;
}

float AudioLevelMeterPattern::applyNoiseCompensation(float rmsAc,
                                                     bool playbackPlaying) {
  const float measuredPower = rmsAc * rmsAc;
  if (!playbackPlaying) {
    // Learn only while playback is stopped/paused. During playback the noise
    // reference is frozen so real quiet passages do not erase the signal.
    const float response = noiseBaselineInitialized_ ? 0.02f : 1.0f;
    noisePower_ += response * (measuredPower - noisePower_);
    noiseBaselineInitialized_ = true;
    noiseFloorRms_ = sqrtf(max(0.0f, noisePower_));
    lastBeatValue_ = 0.0f;
    return 0.0f;
  }

  const float compensatedPower = measuredPower - noisePower_;
  const float compensated = sqrtf(max(0.0f, compensatedPower));
  constexpr float noiseGateCounts = 2.0f;
  if (compensated <= noiseGateCounts) return 0.0f;
  return compensated - noiseGateCounts;
}

void AudioLevelMeterPattern::updateDisplayFromAmplitude(
    LedPanel& panel, const VisualContext& context, float amplitude) {
  const float response = amplitude > envelope_ ? 0.50f : 0.06f;
  envelope_ += response * (amplitude - envelope_);
  if (envelope_ > peak_) peak_ = envelope_;
  else peak_ = max(64.0f, peak_ * 0.9975f);

  const float minimumReference = max(64.0f, noiseFloorRms_ * 2.0f + 32.0f);
  const float reference = max(peak_, minimumReference);
  float normalized = constrain(envelope_ / reference, 0.0f, 1.0f);
  const bool beatAllowed = context.audio.trackPlaying &&
                           context.nowMs - lastBeatMs_ > 140U;
  if (beatAllowed && normalized >= 0.16f && lastBeatValue_ < 0.12f) {
    lastBeatMs_ = context.nowMs;
    if (diagnosticsEnabled_) ++diagnosticsTransientCount_;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      maximumHeight_[bar] = random(30, 61);
    }
  }
  lastBeatValue_ = normalized;

  if (diagnosticsEnabled_) {
    ++diagnosticsDisplayCount_;
    if (normalized >= 1.0f) ++diagnosticsSaturatedDisplayCount_;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barMask_ & (1U << bar))) continue;
    const uint16_t height = static_cast<uint16_t>(normalized * maximumHeight_[bar] + 0.5f);
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      panel.setBarPixel(bar, position,
                        position < height ? colorForHeight(position) : CRGB::Black);
    }
  }
}

void AudioLevelMeterPattern::startDiagnostics() {
  diagnosticsEnabled_ = true;
  diagnosticsStartedMs_ = millis();
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  diagnosticsHeaderPending_ = true;
  diagnosticsHeaderOffset_ = 0;
  resetDiagnosticWindow(diagnosticsStartedMs_);
  writeDiagnosticHeader();
}

void AudioLevelMeterPattern::stopDiagnostics() {
  if (!diagnosticsEnabled_) return;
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
  diagnosticsHasLastSample_ = false;
  diagnosticsRuntimeInitialized_ = false;
  diagnosticsHeaderPending_ = diagnosticsEnabled_;
  diagnosticsHeaderOffset_ = 0;
  resetDiagnosticWindow(nowMs);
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
    const A0AudioAcquisition::Window& window, uint32_t rmsAc) {
  diagnosticsAcceptedSamples_ += window.sampleCount;
  diagnosticsMinAdc_ = min(diagnosticsMinAdc_, window.minAdc);
  diagnosticsMaxAdc_ = max(diagnosticsMaxAdc_, window.maxAdc);
  diagnosticsSumAdc_ += window.sumAdc;
  diagnosticsSumAdcSquared_ += window.sumAdcSquared;
  diagnosticsNearLowCount_ += window.nearLowCount;
  diagnosticsNearHighCount_ += window.nearHighCount;
  diagnosticsSumAbsDistance_ +=
      static_cast<uint64_t>(rmsAc) * window.sampleCount;
  if (window.sampleCount > 1) {
    diagnosticsGapSumUs_ += window.lastSampleUs - window.firstSampleUs;
    diagnosticsGapCount_ += window.sampleCount - 1;
  }
  diagnosticsMaxGapUs_ = max(diagnosticsMaxGapUs_, window.maxGapUs);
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
}

bool AudioLevelMeterPattern::writeDiagnosticLine(const char* line) {
  const size_t length = strlen(line);
  return Serial.write(reinterpret_cast<const uint8_t*>(line), length) == length;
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
      "volume_attenuation\n"
      "A0_ACQ_CSV,elapsed_ms,target_hz,native_bits,native_full_scale,"
      "total_samples,timer_ticks,"
      "dropped_timer_ticks,published_windows,incomplete_windows,"
      "dropped_windows,max_gap_us,volume_ready,voltage_ready,"
      "last_audio_native,last_volume_native,last_voltage_native,"
      "scan_read_errors,display_updates,display_saturated_updates\n";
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
  const float currentNormalized = constrain(envelope_ / peak_, 0.0f, 2.0f);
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
      "%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%lu,%u,%u\n",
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
      static_cast<unsigned int>(diagnosticsVolumeAttenuation_));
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
