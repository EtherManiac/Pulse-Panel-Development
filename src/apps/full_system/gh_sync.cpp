#include "apps/full_system/gh_sync.h"

#include <Arduino.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "config/pin_config.h"
#include "patterns/guitar_hero_stage1.h"
#include "playlists/audio_meter_playlist.h"

GhSync ghSync;

namespace {
constexpr char headers[] =
    "GH_SYNC_FRAME_CSV,session,seq,acq_center_ms,chart_ms,a0_rms,a2_rms,valid,playing\n"
    "GH_SYNC_BEAT_CSV,session,acq_center_ms,chart_ms,source,beat_count,bpm,confidence,phase,subdivision\n"
    "GH_SYNC_STATUS_CSV,session,elapsed_ms,chart_ms,expected_chart_bpm,estimated_bpm,bpm_confidence,a0_valid,a2_valid,decoder_ms,frames,missed_windows,serial_drops,max_frame_us,max_audio_service_gap_us\n"
    "GH_SYNC_EVENT_CSV,session,elapsed_ms,event\n"
    "GH_SYNC_NOTE_CSV,session,elapsed_ms,next_spawn_index\n";

// Uno R4 WiFi Serial is the bridge UART. Its availableForWrite() is a stub
// and UART::write spins until TX_EMPTY. Reuse the installed FSP transmitter
// and its normal interrupts, without reconfiguring the UART or its pins.
sci_uart_instance_ctrl_t* console = nullptr;

bool openConsole() {
  if (console) return true;
  for (uint8_t i = 0; i < BSP_ICU_VECTOR_MAX_ENTRIES; ++i) {
    const auto event = R_ICU->IELSR_b[i].IELS;
    int channel = -1;
    switch (event) {
      case ELC_EVENT_SCI0_TXI: channel = 0; break;
      case ELC_EVENT_SCI1_TXI: channel = 1; break;
      case ELC_EVENT_SCI2_TXI: channel = 2; break;
      case ELC_EVENT_SCI9_TXI: channel = 9; break;
    }
    if (channel < 0 || UART::g_uarts[channel] != &Serial) continue;
    auto* port = static_cast<sci_uart_instance_ctrl_t*>(
        R_FSP_IsrContextGet(static_cast<IRQn_Type>(i)));
    if (!port || !port->p_cfg || port->p_cfg->channel != channel ||
        port->p_cfg->txi_irq != i || !port->p_reg) continue;
    console = port;
    return true;
  }
  return false;
}

int32_t ms(int32_t us) {
  return (us + (us < 0 ? -500 : 500)) / 1000;
}
}  // namespace

bool GhSync::sending() const {
  return pending() && console &&
         (console->p_reg->SCR_b.TIE || console->p_reg->SCR_b.TEIE);
}

void GhSync::service() {
  if (!pending() || sending()) return;
  if (flight_) {
    size_ -= flight_;
    memmove(queue_, queue_ + flight_, size_);
    flight_ = 0;
  }
  if (!size_ && !headers_ && result_) footer();
  // Append only complete header lines. Even an immediate duplicate START
  // or STOP cannot insert text midway through a CSV schema.
  if (headers_) {
    const size_t count = strchr(headers_, '\n') + 1 - headers_;
    if (size_ + count <= sizeof(queue_)) {
      memcpy(queue_ + size_, headers_, count);
      size_ += count;
      headers_ += count;
      if (!*headers_) headers_ = nullptr;
    }
  }
  if (size_) {
    const uint16_t count = min<uint16_t>(size_, 80);
    if (R_SCI_UART_Write(console, queue_, count) == FSP_SUCCESS) flight_ = count;
  }
}

void GhSync::line(const char* format, ...) {
  char row[180];
  va_list args;
  va_start(args, format);
  const int n = vsnprintf(row, sizeof(row), format, args);
  va_end(args);
  if (n < 0 || size_t(n) >= sizeof(row) || size_ + n + 1 > int(sizeof(queue_))) {
    ++drops_;
    return;
  }
  memcpy(queue_ + size_, row, n);
  size_ += n;
  queue_[size_++] = '\n';
}

void GhSync::reject(const char* reason) {
  line("GH_SYNC_REJECT,%u,%s", session_, reason);
}

int32_t GhSync::elapsed(uint32_t when) const {
  return ms(static_cast<int32_t>(when - t0_));
}

int32_t GhSync::chart(uint32_t when) const {
  return timing_.chartMs(static_cast<int32_t>(when - zeroUs_), 1000);
}

void GhSync::event(const char* name, uint32_t when) {
  line("GH_SYNC_EVENT,%u,%ld,%s", session_, long(elapsed(when)), name);
}

bool GhSync::begin(uint16_t track, GuitarHeroTiming timing) {
  if (!openConsole()) {
    Serial.println(F("GH_SYNC_REJECT,0,NO_ASYNC_UART"));
    return false;
  }
  const uint16_t next = session_ + 1;
  *this = GhSync{};
  session_ = next ? next : 1;
  selectedUs_ = micros();
  auto& meter = audioMeterPattern();
  if (meter.diagnosticsEnabled() || meter.acquisitionActive() ||
      !meter.acquisition_.begin(meter.analogPin_, Pins::volumeSlider,
                                Pins::widebandAudioInput, false)) {
    reject("ADC_UNAVAILABLE");
    return false;
  }
  active_ = true;
  timing_ = timing;
  headers_ = headers;
  line("GH_SYNC_BEGIN,%u,track=%u,global_scale=%u/%u,song_scale=%u/%u,"
       "latency_ms=%d,sync_ms=%d,origin_offset_ms=%d,pre_roll_ms=%lu",
       session_, track, GuitarHeroTiming::globalScaleNumerator,
       GuitarHeroTiming::scaleDenominator, timing_.songScaleNumerator,
       GuitarHeroTiming::scaleDenominator, GuitarHeroTiming::audioStartLatencyMs,
       GuitarHeroTiming::globalSyncOffsetMs, GuitarHeroTiming::chartOriginOffsetMs,
       GuitarHeroStage1::preRollMs);
  line("GH_SYNC_META,%u,rms=AC_counts,confidence=0..1,phase=NA,beat_count=onset_windows,grid=1/8,decimation=1", session_);
  return true;
}

void GhSync::preRoll(uint32_t nowMs) {
  // millis and micros share AGT0 on this board. Multiplication modulo
  // 2^32 places even a wrapped game timestamp in the ADC time domain.
  preRollUs_ = nowMs * 1000U;
}

void GhSync::beforePlay() {
  auto& meter = audioMeterPattern();
  auto& adc = meter.acquisition_;
  meter.blend_.startTrack(micros(), false);
  adc.discardWindows();
  initialInvalid_ = adc.incompleteWindows();
  sequence_ = adc.publishedWindows() + initialInvalid_;
  errors_ = adc.scanReadErrors();
  started_ = true;
  t0_ = micros();
}

void GhSync::afterPlay(bool accepted, bool playing, uint32_t zeroMs) {
  zeroUs_ = zeroMs * 1000U;
  const uint32_t now = micros();
  lastStatus_ = lastService_ = t0_;
  lastFrame_ = now;
  audioMeterPattern().blend_.resync(t0_);
  event("SELECT", selectedUs_);
  event("CHART_START", preRollUs_);
  event("PLAY_COMMAND", t0_);
  event(accepted ? "PLAY_ACCEPTED" : "PLAY_FAILED", now);
  playing_ = accepted && playing;
  if (playing_) {
    firstPlayingUs_ = now;
    event("FIRST_PLAYING", now);
  }
  line("GH_SYNC_ORIGIN,%u,%ld", session_, long(elapsed(zeroUs_)));
}

void GhSync::audioService() {
  const uint32_t now = micros();
  const uint32_t gap = now - lastService_;
  lastService_ = now;
  if (gap > 40000)
    line("GH_SYNC_SERVICE_GAP,%u,%ld,%lu", session_, long(elapsed(now)), gap);
  maxServiceGap_ = max(maxServiceGap_, gap);
}

void GhSync::windows(uint8_t attenuation) {
  auto& meter = audioMeterPattern();
  auto& adc = meter.acquisition_;
  meter.setAppliedAttenuation(attenuation);
  A0AudioAcquisition::Window w;
  for (uint8_t i = 0; i < A0AudioAcquisition::windowCapacity; ++i) {
    if (!adc.consumeWindow(w)) break;
    const uint32_t span = w.lastSampleUs - w.firstSampleUs;
    const uint32_t center = w.firstSampleUs + span / 2;
    const uint32_t gap = w.sequence - sequence_ - 1;
    missed_ += gap;
    sequence_ = w.sequence;
    const long t = elapsed(center), c = chart(center);
    if (gap) line("GH_SYNC_GAP,%u,%ld,%lu", session_, t, gap);
    if (!frames_) event("FIRST_WINDOW", center);
    if (frames_) maxGap_ = max(maxGap_, w.firstSampleUs - lastSample_);
    maxGap_ = max(maxGap_, w.maxGapUs);
    lastSample_ = w.lastSampleUs;
    const uint16_t n = w.sampleCount;
    hz_ = span ? (n - 1U) * 1000000U / span : 0;
    // The shared ISR publishes only paired scans and discards short
    // windows. Its sequence still advances for every discarded window.
    const float bass = meter.windowRms(w.sumAdc, w.sumAdcSquared, n);
    const float wide = meter.windowRms(w.widebandSum, w.widebandSumSquared, n);
    const unsigned a = bass * 100 + 0.5f, b = wide * 100 + 0.5f;
    const bool playing = playing_ && int32_t(center - firstPlayingUs_) >= 0;
    ++frames_;
    line("GH_SYNC_FRAME,%u,%lu,%ld,%ld,%u.%02u,%u.%02u,1,%u",
         session_, sequence_, t, c, a / 100, a % 100, b / 100, b % 100, playing);

    // A fresh result for each window prevents the visual frame's OR-ed
    // pulses from duplicating detections when two summaries arrive together.
    MusicAnalysis m{};
    meter.blend_.process(w.lastSampleUs, playing, meter.volumeCompensationFactor_,
                         float(w.sumAdc) / n, bass, float(w.widebandSum) / n,
                         wide, 0, m);
    bpm_ = m.bpm * 100 + 0.5f;
    confidence_ = m.confidence * 1000 + 0.5f;
    const bool onset = m.bassOnset || m.widebandOnset;
    if (onset) ++onsets_;
    if (onset || m.subdivision) {
      const char* source = m.bassOnset ? (m.widebandOnset ? "A0+A2_ONSET" : "A0_ONSET")
                                      : (m.widebandOnset ? "A2_ONSET" : "GRID");
      line("GH_SYNC_BEAT,%u,%ld,%ld,%s,%lu,%lu.%02lu,%lu.%03lu,NA,%u",
           session_, t, c, source, onsets_, bpm_ / 100, bpm_ % 100,
           confidence_ / 1000, confidence_ % 1000, m.subdivision);
      line("GH_SYNC_DETECTED,%u,%lu,%ld", session_, sequence_, long(elapsed(w.lastSampleUs)));
    }
  }
}

void GhSync::update(int32_t stageMs, uint16_t nextNote, uint8_t attenuation, bool playing) {
  const uint32_t now = micros();
  maxFrame_ = max(maxFrame_, now - lastFrame_);
  lastFrame_ = now;
  if (playing && !playing_) {
    firstPlayingUs_ = now;
    event("FIRST_PLAYING", now);
    playing_ = true;
  }
  // At EOF the queued windows still preceded the observed stop.
  windows(attenuation);
  playing_ = playing;
  // Compare the game's actual frame timestamp with wall time at render
  // entry. A large difference can indicate a stale or stalled frame.
  const int32_t lag = chart(now) - stageMs;
  const bool stale = lag > 20 || lag < -2;
  if (stale && !divergent_)
    line("GH_SYNC_CHART_DIVERGENCE,%u,%ld,%ld", session_, long(elapsed(now)), long(lag));
  divergent_ = stale;
  if (now - lastStatus_ < 1000000U) return;
  lastStatus_ = now;
  const bool valid = frames_ && int32_t(now - lastSample_) <= 60000;
  line("GH_SYNC_STATUS,%u,%ld,%ld,NA,%lu.%02lu,%lu.%03lu,%u,%u,NA,%lu,%lu,%lu,%lu,%lu",
       session_, long(elapsed(now)), long(chart(now)), bpm_ / 100, bpm_ % 100,
       confidence_ / 1000, confidence_ % 1000, valid, valid, frames_, missed_,
       drops_, maxFrame_, maxServiceGap_);
  line("GH_SYNC_NOTE,%u,%ld,%u", session_, long(elapsed(now)), nextNote);
}

void GhSync::finish(const char* reason) {
  if (!active_) return;
  endUs_ = started_ && !playing_ ? lastFrame_ : micros();
  auto& meter = audioMeterPattern();
  auto& adc = meter.acquisition_;
  adc.stop(false);
  if (started_) {
    invalid_ = adc.incompleteWindows() - initialInvalid_;
    errors_ = adc.scanReadErrors() - errors_;
    missed_ += adc.publishedWindows() + adc.incompleteWindows() - sequence_;
    meter.blend_.discardLog();
  } else {
    errors_ = 0;
  }
  active_ = false;
  result_ = reason;  // Retain the terminal records even if the queue is full.
}

void GhSync::footer() {
  if (started_) event(result_, endUs_);
  else line("GH_SYNC_EVENT,%u,NA,%s", session_, result_);
  line("GH_SYNC_TOTAL,%u,a0_hz=%lu,a2_hz=%lu,invalid=%lu,scan_errors=%lu,max_sample_gap_us=%lu,max_frame_us=%lu,max_audio_service_gap_us=%lu",
       session_, hz_, hz_, invalid_, errors_, maxGap_, maxFrame_, maxServiceGap_);
  line("GH_SYNC_END,%u,%s,frames=%lu,missed_windows=%lu,serial_drops=%lu",
       session_, result_, frames_, missed_, drops_);
  result_ = nullptr;
}
