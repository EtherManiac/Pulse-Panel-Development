#include "apps/audio_band_diagnostic.h"

#include <math.h>
#include <string.h>
#include "config/audio_config.h"
#include "patterns/audio_level_meter_pattern.h"

namespace {
using Adc = A0AudioAcquisition;
using Timing = DualAudioCapture::Timing;
constexpr uint16_t marginMs = 250;
constexpr int16_t offsetMs = 0;  // Positive shifts all acceptance intervals later.
constexpr float minSnrDb = 6.0f;
constexpr float nonlinearDb = 1.5f;
constexpr uint16_t stepMs = 2000, stableGuardMs = 25;
constexpr uint32_t durationUs = DualAudioCapture::durationMs * 1000UL;
static_assert(marginMs < stepMs / 2 && abs(offsetMs) <= marginMs, "Invalid audio window");

// A0_A2_Diagnostic_Timetable.csv. Every row lasts 2000 ms. Tone stable
// intervals omit 25 ms from both ends, silence uses its full interval.
// Preserve the CSV's independently rounded gains and ratio in milli-dB.
struct Step {
  uint16_t start, hz;
  int8_t dbfs;
  int16_t a0, a2, ratio;
};
constexpr Step steps[] = {
    {0, 0, 0, 0, 0, 0},
    {2000, 50, -30, -5856, -5744, 111},
    {4500, 50, -18, -5856, -5744, 111},
    {7000, 50, -6, -5856, -5744, 111},
    {9500, 150, -30, -6579, -5788, 790},
    {12000, 150, -18, -6579, -5788, 790},
    {14500, 150, -6, -6579, -5788, 790},
    {17000, 330, -30, -8787, -5973, 2813},
    {19500, 330, -18, -8787, -5973, 2813},
    {22000, 330, -6, -8787, -5973, 2813},
    {24500, 600, -30, -12128, -6471, 5657},
    {27000, 600, -18, -12128, -6471, 5657},
    {29500, 600, -6, -12128, -6471, 5657},
    {32000, 1000, -30, -15871, -7528, 8343},
    {34500, 1000, -18, -15871, -7528, 8343},
    {37000, 1000, -6, -15871, -7528, 8343},
    {39500, 1400, -30, -18581, -8747, 9834},
    {42000, 1400, -18, -18581, -8747, 9834},
    {44500, 1400, -6, -18581, -8747, 9834},
    {47000, 1800, -30, -20674, -9974, 10700},
    {49500, 1800, -18, -20674, -9974, 10700},
    {52000, 1800, -6, -20674, -9974, 10700},
    {54500, 3000, -30, -25020, -13211, 11809},
    {57000, 3000, -18, -25020, -13211, 11809},
    {59500, 3000, -6, -25020, -13211, 11809},
    {62000, 0, 0, 0, 0, 0},
};
constexpr uint8_t stepCount = sizeof(steps) / sizeof(steps[0]);
static_assert(stepCount == 26 && steps[25].start + stepMs == DualAudioCapture::durationMs,
              "Check diagnostic timetable");

float rate(const Timing& timing) {
  return timing.last > timing.first ?
      1.0e6f * (timing.count - 1) / (timing.last - timing.first) : 0;
}
float meanGap(const Timing& timing) {
  return timing.count > 1 ? float(timing.last - timing.first) / (timing.count - 1) : NAN;
}
float db(float ratio) { return ratio > 0 ? 20.0f * log10f(ratio) : NAN; }

float meanAbsolute(const DualAudioCapture::Channel& c, double mean, uint32_t n) {
  if (!n || mean < c.base || mean > c.base + c.bins) return NAN;
  uint32_t below = c.below, sum = c.belowSum;
  for (int i = 0; i < c.bins && c.base + i < mean; ++i) {
    below += c.histogram[i];
    sum += c.histogram[i] * (c.base + i);
  }
  // The deviations below and above the arithmetic mean have equal mass.
  return float(2.0 * (mean * below - sum) / n);
}
}  // namespace

void AudioBandDiagnostic::Csv::headers() {
  static const char text[] =
      "AUDIO_BAND_META_CSV,track,duration_ms,bits,full_scale,target_hz_per_channel,attenuation,margin_ms,csv_guard_ms,offset_ms,min_snr_db,nonlinear_db,alignment,clock,skew_method\n"
      "AUDIO_BAND_DIAG_CSV,step,channel,hz,peak_dbfs,first_us,last_us,samples,rate_hz,min,max,mean,p2p,ac_rms,mean_abs_ac,initial_noise_rms,signal_rms,snr_db,near_low,near_high,mean_gap_us,max_gap_us,envelope,adaptive_reference,normalized,display,transients,attenuation,valid,noise_limited,clipping,out_of_band,nominal_gain_db,bias_delta,a1_span,gate_begin_us,gate_end_us,mad_valid\n"
      "AUDIO_BAND_COMPARE_CSV,step,hz,peak_dbfs,a0_rms,a2_rms,a0_corrected,a2_corrected,raw_ratio,corrected_ratio,raw_db,corrected_db,nominal_db,raw_error_db,corrected_error_db,valid,out_of_band,in_band_eligible\n"
      "AUDIO_BAND_LINEARITY_CSV,hz,channel,low_mid_ratio,low_mid_db,low_mid_error_db,mid_high_ratio,mid_high_db,mid_high_error_db,expected_db,nonlinear,valid,out_of_band,in_band_eligible\n"
      "AUDIO_BAND_ACQ_CSV,elapsed_us,paired_samples,a0_hz,a2_hz,mean_gap_us,max_gap_us,mean_scan_bound_us,max_scan_bound_us,ticks,dropped_ticks,estimated_missing_pairs,published_20ms,incomplete_20ms,overwritten_20ms,adc_errors,windows,missing_windows,incomplete_windows,volume_checks,attenuation,serial_backpressure,serial_lost_bytes\n";
  header_ = text;
  left_ = sizeof(text) - 1;
}

size_t AudioBandDiagnostic::Csv::write(uint8_t byte) {
  if (size_ >= sizeof(data_)) {
    ++lostBytes;
    return 0;
  }
  data_[size_++] = byte;
  return 1;
}

void AudioBandDiagnostic::Csv::service() {
  if (!pending()) return;
  // The R4 WiFi bridge is a UART. Its inherited availableForWrite()
  // always returns zero. Bound each write to ~2.8 ms at 115200 baud.
  const size_t n = min<int>(32, header_ ? left_ : size_ - sent_);
  const char* p = header_ ? header_ : data_ + sent_;
  const size_t written = Serial.write(reinterpret_cast<const uint8_t*>(p), n);
  if (written < n) ++blocked;
  if (header_) {
    header_ += written;
    left_ -= written;
    if (!left_) header_ = nullptr;
  } else {
    sent_ += written;
    if (sent_ == size_) sent_ = size_ = 0;
  }
}

// Only called before playback starts or after detaching the ADC tap.
void AudioBandDiagnostic::Csv::flushBounded() {
  const uint32_t start = millis();
  while (pending() && millis() - start < 200) service();
  if (pending()) {
    lostBytes += left_ + size_ - sent_;
    header_ = nullptr;
    left_ = sent_ = size_ = 0;
  }
}

void AudioBandDiagnostic::armWindow() {
  auto& w = capture_.window;
  memset(static_cast<void*>(&w), 0, sizeof(w));
  for (uint8_t ch = 0; ch < 2; ++ch) {
    w.channel[ch].minimum = Adc::nativeFullScale;
    w.channel[ch].base = step_ ? int(bias_[ch] + 0.5f) - DualAudioCapture::Channel::bins / 2
                               : INT16_MIN;
  }
  const Step& s = steps[step_];
  const int guard = max<int>(marginMs, s.hz ? stableGuardMs : 0);
  w.beginUs = (int(s.start) + guard + offsetMs) * 1000UL;
  w.endUs = (int(s.start) + stepMs - guard + offsetMs) * 1000UL;
  processing_ = {};
  __DMB();
  capture_.armed = true;
}

bool AudioBandDiagnostic::verifyVolume(AudioPlayer& audio) {
  const uint16_t reg = audio.volumeRegister();
  ++volumeChecks_;
  if (reg != uint16_t(attenuation_ * 257U)) {
    error_ = "attenuation_mismatch";
    csv_.print("AUDIO_BAND_VOLUME_ERROR");
    csv_.field(reg >> 8);
    csv_.field(reg & 255);
    csv_.println();
    return false;
  }
  return true;
}

void AudioBandDiagnostic::saveMeter(AudioLevelMeterPattern& m) {
  static_assert(sizeof(saved_.history) == sizeof(m.normalizationHistory_) &&
                sizeof(saved_.histogram) == sizeof(m.normalizationHistogram_),
                "Check normalization snapshot sizes");
  memcpy(saved_.history, m.normalizationHistory_, sizeof(saved_.history));
  memcpy(saved_.histogram, m.normalizationHistogram_, sizeof(saved_.histogram));
  saved_.count = m.normalizationHistoryCount_;
  saved_.index = m.normalizationHistoryIndex_;
  saved_.decimation = m.normalizationDecimation_;
  saved_.start = m.normalizationStartUs_;
  saved_.update = m.normalizationLastUpdateUs_;
  saved_.learning = m.normalizationLearning_;
  saved_.hasReference = m.normalizationHasReference_;
  saved_.reference = m.trackReference_;
  saved_.envelope = m.envelope_;
  saved_.volumeEnvelope = m.volumeEnvelope_;
  m.bandTestActive_ = true;
  m.clearTrackNormalization();
  m.resetVisualMotion();
}

void AudioBandDiagnostic::restoreMeter(AudioLevelMeterPattern& m) {
  const uint32_t paused = capture_.epochUs ? micros() - capture_.epochUs : 0;
  memcpy(m.normalizationHistory_, saved_.history, sizeof(saved_.history));
  memcpy(m.normalizationHistogram_, saved_.histogram, sizeof(saved_.histogram));
  m.normalizationHistoryCount_ = saved_.count;
  m.normalizationHistoryIndex_ = saved_.index;
  m.normalizationDecimation_ = saved_.decimation;
  m.normalizationStartUs_ = saved_.start ? saved_.start + paused : 0;
  m.normalizationLastUpdateUs_ = saved_.update ? saved_.update + paused : 0;
  m.normalizationLearning_ = saved_.learning;
  m.normalizationHasReference_ = saved_.hasReference;
  m.trackReference_ = saved_.reference;
  m.envelope_ = saved_.envelope;
  m.volumeEnvelope_ = saved_.volumeEnvelope;
  m.envelopeLastSampleUs_ = m.volumeEnvelopeLastSampleUs_ = micros();
  m.bandTestActive_ = false;
  m.normalizedAudio_ = m.blend_.level();
  m.setAppliedAttenuation(savedAttenuation_);
  m.resetVisualMotion();
}

bool AudioBandDiagnostic::begin(AppContext& c, AudioLevelMeterPattern& m) {
  m.blend_.finishLog();
  Serial.println(F("AUDIO_BAND_BEGIN,9008.mp3"));
  auto& adc = m.acquisition_;
  if (!adc.active()) {
    Serial.println(F("AUDIO_BAND_ERROR,paired_adc_unavailable"));
    return false;
  }
  savedAttenuation_ = c.audioState.appliedAttenuation;
  c.audio.bookmark(bookmark_);
  c.audio.stop();
  csv_.headers();
  csv_.flushBounded();
  saveMeter(m);
  armWindow();
  attenuation_ = constrain(AudioConfig::bandDiagnosticAttenuation,
                           AudioConfig::volumeSliderMaxAttenuation,
                           AudioConfig::volumeSliderMinAttenuation);
  c.audio.setVolume(attenuation_, attenuation_);
  c.audioState.appliedAttenuation = attenuation_;
  if (!c.audio.play(AudioConfig::bandDiagnosticTrack)) {
    error_ = "cannot_play_9008";
    finish(c, m, false);
    return false;
  }
  // Match the existing Music Maker playback epoch, immediately after its
  // initial buffer fill. Both inputs use this one wrap-safe microsecond clock.
  adc.discardWindows();
  capture_.epochUs = micros();
  baseline_ = {adc.timerTicks(), adc.droppedTimerTicks(), adc.scanReadErrors(),
               adc.publishedWindows(), adc.incompleteWindows(), adc.droppedWindows()};
  adc.setCapture(&capture_);
  c.audioState.trackPlaying = true;
  csv_.print("AUDIO_BAND_META");
  csv_.field(AudioConfig::bandDiagnosticTrack);
  csv_.field(capture_.durationMs);
  csv_.field(Adc::nativeResolutionBits);
  csv_.field(Adc::nativeFullScale);
  csv_.field(Adc::targetSampleRateHz);
  csv_.field(attenuation_);
  csv_.field(marginMs);
  csv_.field(stableGuardMs);
  csv_.field(offsetMs);
  csv_.field(minSnrDb);
  csv_.field(nonlinearDb);
  csv_.println(",right,scan_complete_us,trigger_to_callback_upper_bound");
  verifyVolume(c.audio);
  return true;
}

bool AudioBandDiagnostic::update(AppContext& c, AudioLevelMeterPattern& m) {
  if (error_) return true;
  csv_.service();
  c.audio.update();
  const uint32_t us = micros() - capture_.epochUs;
  if (us < durationUs - 250000 && !c.audio.isPlaying()) {
    error_ = "early_audio_end";
    return true;
  }
  if (us - lastCheckUs_ >= 1000000UL) {
    lastCheckUs_ = us;
    if (!verifyVolume(c.audio)) return true;
  }
  if (step_ < stepCount) {
    auto& w = capture_.window;
    // The controlled test keeps the original A0-only display columns.
    // Its A2 measurements come directly from the paired ADC capture.
    const uint32_t frameUs = m.derivativeLastSampleUs_ - capture_.epochUs;
    if (frameUs >= w.beginUs && frameUs < w.endUs) {
      processing_.available = true;
      processing_.envelope = m.envelope_;
      processing_.reference = m.trackReference_;
      processing_.normalized = m.normalizedAudio_;
      processing_.display = m.visualHeight_ / LedConfig::ledsPerBar;
      const uint32_t eventUs = m.lastTransientUs_ - capture_.epochUs;
      if (eventUs >= w.beginUs && eventUs < w.endUs &&
          m.lastTransientUs_ != processing_.lastTransient) {
        ++processing_.transients;
        processing_.lastTransient = m.lastTransientUs_;
      }
    }
    if (us >= w.endUs) {
      capture_.armed = false;
      __DMB();
      c.audio.update();
      reportWindow();
      if (++step_ < stepCount) armWindow();
      c.audio.update();
      if (csv_.lostBytes) error_ = "serial_overrun";
    }
  }
  if (us >= durationUs && step_ != stepCount) error_ = "unfinished_schedule";
  return error_ || us >= durationUs;
}

void AudioBandDiagnostic::status() {
  csv_.print("AUDIO_BAND_STATUS");
  csv_.field(step_);
  csv_.field((micros() - capture_.epochUs) / 1000UL);
  csv_.field(attenuation_);
  csv_.println();
}

void AudioBandDiagnostic::reportWindow() {
  const auto& w = capture_.window;
  const Timing& t = w.timing;
  const uint32_t expected = (w.endUs - w.beginUs) / (1000000UL / Adc::targetSampleRateHz);
  const bool ok = t.count && t.count * 100 >= expected * 95 &&
                  t.first < w.beginUs + 2000 && t.last + 2000 >= w.endUs &&
                  t.maxGap <= 2000;
  if (!t.count) ++missing_;
  else if (!ok) ++incomplete_;
  const float sampleHz = t.count > 1 ? rate(t) : Adc::targetSampleRateHz;
  const bool out = 2 * steps[step_].hz >= sampleHz;
  reportChannel(0, ok, out);
  reportChannel(1, ok, out);
  if (steps[step_].hz) {
    reportComparison();
    if (step_ % 3 == 0) {
      reportLinearity(0);
      reportLinearity(1);
    }
  }
}

void AudioBandDiagnostic::reportChannel(uint8_t ch, bool timingValid, bool out) {
  const auto& w = capture_.window;
  const auto& c = w.channel[ch];
  const Timing& t = w.timing;
  const Step& s = steps[step_];
  const double mean = t.count ? double(c.sum) / t.count : 0;
  const double variance = t.count ? double(c.squares) / t.count - mean * mean : 0;
  const float rms = sqrt(max(0.0, variance));
  const float mad = meanAbsolute(c, mean, t.count);
  const bool clipped = c.low || c.high;
  if (!step_) {
    noise_[ch] = rms;
    noiseValid_[ch] = timingValid && !clipped;
    bias_[ch] = mean;
  }
  const float signal = sqrtf(max(0.0f, rms * rms - noise_[ch] * noise_[ch]));
  const float snr = noise_[ch] > 0 ? db(signal / noise_[ch]) : NAN;
  const bool limited = s.hz && (!noiseValid_[ch] || signal < 1.0f ||
                               (noise_[ch] > 0 && snr < minSnrDb));
  const bool valid = timingValid && !limited && !clipped;
  if (s.hz) results_[ch][(step_ - 1) % 3] = {
      t.count ? rms : NAN, t.count && noiseValid_[ch] ? signal : NAN, valid, out};

  csv_.print("AUDIO_BAND_DIAG");
  csv_.field(step_);
  csv_.field(ch ? "A2" : "A0");
  csv_.field(s.hz);
  if (s.hz) csv_.field(s.dbfs); else csv_.print(',');
  if (t.count) { csv_.field(t.first); csv_.field(t.last); }
  else csv_.print(",,");
  csv_.field(t.count);
  csv_.field(rate(t));
  if (t.count) {
    csv_.field(c.minimum);
    csv_.field(c.maximum);
    csv_.field(float(mean));
    csv_.field(c.maximum - c.minimum);
    csv_.field(rms);
    csv_.field(mad);
  } else csv_.print(",,,,,,");
  csv_.field(noiseValid_[ch] ? noise_[ch] : NAN);
  csv_.field(noiseValid_[ch] && t.count ? signal : NAN);
  csv_.field(noiseValid_[ch] && t.count ? snr : NAN);
  csv_.field(c.low);
  csv_.field(c.high);
  csv_.field(meanGap(t));
  csv_.field(t.maxGap);
  if (!ch && processing_.available) {
    csv_.field(processing_.envelope);
    csv_.field(processing_.reference);
    csv_.field(processing_.normalized);
    csv_.field(processing_.display);
    csv_.field(processing_.transients);
  } else csv_.print(",,,,,");
  csv_.field(attenuation_);
  csv_.field(valid);
  csv_.field(limited);
  csv_.field(clipped);
  csv_.field(out);
  csv_.field(s.hz ? (ch ? s.a2 : s.a0) * 0.001f : NAN);
  csv_.field(t.count ? float(mean) - bias_[ch] : NAN);
  csv_.field(w.knobMax - w.knobMin);
  csv_.field(w.beginUs);
  csv_.field(w.endUs);
  csv_.field(isfinite(mad));
  csv_.println();
}

void AudioBandDiagnostic::reportComparison() {
  const uint8_t level = (step_ - 1) % 3;
  const Result& a = results_[0][level];
  const Result& b = results_[1][level];
  const Step& s = steps[step_];
  const bool valid = a.valid && b.valid;
  const float nominal = s.ratio * 0.001f;
  const float raw = valid ? b.raw / a.raw : NAN;
  const float corrected = valid ? b.corrected / a.corrected : NAN;
  csv_.print("AUDIO_BAND_COMPARE");
  csv_.field(step_);
  csv_.field(s.hz);
  csv_.field(s.dbfs);
  csv_.field(a.raw);
  csv_.field(b.raw);
  csv_.field(a.corrected);
  csv_.field(b.corrected);
  csv_.field(raw);
  csv_.field(corrected);
  csv_.field(db(raw));
  csv_.field(db(corrected));
  csv_.field(nominal);
  csv_.field(db(raw) - nominal);
  csv_.field(db(corrected) - nominal);
  csv_.field(valid);
  csv_.field(a.outOfBand);
  csv_.field(valid && !a.outOfBand);
  csv_.println();
}

void AudioBandDiagnostic::reportLinearity(uint8_t ch) {
  const Result* a = results_[ch];
  const bool out = a[0].outOfBand || a[1].outOfBand || a[2].outOfBand;
  bool valid = true, nonlinear = false;
  csv_.print("AUDIO_BAND_LINEARITY");
  csv_.field(steps[step_].hz);
  csv_.field(ch ? "A2" : "A0");
  for (int i = 1; i <= 2; ++i) {
    if (a[i - 1].valid && a[i].valid) {
      const float ratio = a[i].corrected / a[i - 1].corrected;
      const float gain = db(ratio);
      csv_.field(ratio);
      csv_.field(gain);
      csv_.field(gain - 12);
      if (fabsf(gain - 12) > nonlinearDb) nonlinear = true;
    } else {
      csv_.print(",,,");
      valid = false;
    }
  }
  csv_.field(12);
  csv_.field(nonlinear);
  csv_.field(valid);
  csv_.field(out);
  csv_.field(valid && !out);
  csv_.println();
}

void AudioBandDiagnostic::reportAcquisition(AudioLevelMeterPattern& m) {
  const auto& adc = m.acquisition_;
  const auto& t = capture_.total;
  const uint32_t us = min<uint32_t>(micros() - capture_.epochUs, durationUs);
  const uint32_t expected = us / (1000000UL / Adc::targetSampleRateHz);
  csv_.print("AUDIO_BAND_ACQ");
  csv_.field(us);
  csv_.field(t.count);
  const float throughput = us ? 1.0e6f * t.count / us : 0;
  csv_.field(throughput);
  csv_.field(throughput);
  csv_.field(meanGap(t));
  csv_.field(t.maxGap);
  csv_.field(t.count ? float(capture_.scanSumUs) / t.count : NAN);
  csv_.field(capture_.maxScanUs);
  csv_.field(adc.timerTicks() - baseline_.ticks);
  csv_.field(adc.droppedTimerTicks() - baseline_.dropped);
  csv_.field(expected > t.count ? expected - t.count : 0);
  csv_.field(adc.publishedWindows() - baseline_.published);
  csv_.field(adc.incompleteWindows() - baseline_.incomplete);
  csv_.field(adc.droppedWindows() - baseline_.overwritten);
  csv_.field(adc.scanReadErrors() - baseline_.errors);
  csv_.field(step_);
  csv_.field(missing_);
  csv_.field(incomplete_);
  csv_.field(volumeChecks_);
  csv_.field(attenuation_);
  csv_.field(csv_.blocked);
  csv_.field(csv_.lostBytes);
  csv_.println();
}

void AudioBandDiagnostic::finish(AppContext& c, AudioLevelMeterPattern& m, bool leaving) {
  m.acquisition_.setCapture(nullptr);
  if (volumeChecks_) reportAcquisition(m);
  c.audio.stop();
  c.audio.setVolume(savedAttenuation_, savedAttenuation_);
  c.audioState.appliedAttenuation = savedAttenuation_;
  restoreMeter(m);
  csv_.flushBounded();
  if (!leaving && !c.audio.resume(bookmark_)) error_ = "resume_failed";
  m.acquisition_.discardWindows();
  m.blend_.resync(micros());
  c.audioState.trackPlaying = c.audio.isPlaying();
  if (csv_.lostBytes) {
    Serial.print(F("AUDIO_BAND_ERROR,serial_lost_bytes,"));
    Serial.println(csv_.lostBytes);
  }
  if (leaving || (error_ && !strcmp(error_, "cancelled"))) {
    Serial.println(F("AUDIO_BAND_CANCELLED"));
  } else if (error_) {
    Serial.print(F("AUDIO_BAND_ERROR,"));
    Serial.println(error_);
  } else if (!csv_.lostBytes) {
    Serial.println(F("AUDIO_BAND_COMPLETE"));
  }
}
