#include "audio/eq_blend.h"

#include <Arduino.h>
#include <math.h>

namespace cfg = EqBlendConfig;

namespace {
float unit(float x) { return constrain(x, 0.0f, 1.0f); }
float approach(float value, float goal, float dtMs, float tauMs) {
  return value + (1.0f - expf(-dtMs / tauMs)) * (goal - value);
}

// Use Arduino's numeric formatting without Strings or printf float support.
class Line : public Print {
 public:
  Line(char* data, uint8_t size) : data_(data), capacity_(size) {}
  size_t write(uint8_t byte) override {
    if (length == capacity_) return 0;
    data_[length++] = byte;
    return 1;
  }
  void field(const char* key, float value) {
    print(key);
    print(value, 2);
  }
  uint8_t length = 0;
 private:
  char* data_;
  uint8_t capacity_;
};
}  // namespace

void EqBlend::Input::reset(const cfg::Channel& cfg) {
  // Keep the hardware noise estimate across songs, never the song gain.
  if (!noisePower) noisePower = cfg.noiseRms * cfg.noiseRms;
  averagePower = noisePower;
  rms = envelope = normalized = score = 0;
  reference = cfg.referenceStart;
  learned = false;
  lastOnsetMs = 0;
  for (auto& bucket : history) bucket = {};
}

void EqBlend::startTrack(uint32_t nowUs, bool announce) {
  finishLog();
  const Preference previous = preference_;
  lastUs_ = nowUs;
  elapsedMs_ = remainderUs_ = decisionMs_ = evaluationMs_ = idleMs_ = 0;
  votes_ = bucket_ = 0;
  verboseDue_ = false;
  preference_ = candidate_ = Preference::Balanced;
  from_ = current_ = target_ = cfg::balancedA0;
  mixLocked_ = false;
  mixMs_ = 0;
  mixPending_ = announce && cfg::logPreferences;
  combined_ = 0;
  grid_.reset();
  tempoReportMs_ = 0;
  tempoDue_ = targetUpdated_ = false;
  bass_.reset(cfg::bass);
  wide_.reset(cfg::wideband);
  if (announce) report(previous, "NEW_TRACK");
}

void EqBlend::Input::measure(const cfg::Channel& tuning, float mean, float raw,
                             float gain, float dtMs, bool playing, bool learnNoise,
                             uint32_t elapsedMs, uint8_t index) {
  dc += 0.10f * (mean - dc);
  rms = raw;  // AC RMS has already removed the exact mean of this window.
  const float power = raw * raw;
  if (!playing) {
    if (learnNoise) {
      // Reject shutdown pops and unconnected/zero readings during a pause.
      const float seed = tuning.noiseRms * tuning.noiseRms;
      noisePower = approach(noisePower, constrain(power, 0.25f * seed, 4 * seed),
                            dtMs, tuning.noiseLearnMs);
    }
    averagePower = noisePower;
    envelope = normalized = 0;
    return;
  }

  // Use sustained excess power for confidence and instantaneous excess for
  // attack. A quiet input fades continuously down to its own noise baseline.
  // Bound the confidence memory so one loud hit cannot hold the noise
  // gate open for seconds after the music stops.
  averagePower = min(3.0f * noisePower,
                     approach(averagePower, power, dtMs, cfg::powerAverageMs));
  const float excess = max(0.0f, averagePower / noisePower - 1.0f);
  const float gate = unit(excess / cfg::gateFullExcessPower);
  const float ac = sqrtf(max(0.0f, power - noisePower));
  const float previous = envelope;
  envelope = approach(previous, ac, dtMs,
                      ac > previous ? tuning.attackMs : tuning.releaseMs);

  // Score before gain, normalization and clipping. The noise-relative
  // minimum rise and refractory period reject repeated small fluctuations.
  Bucket& b = history[index];
  ++b.samples;
  b.sum += envelope;
  b.squares += envelope * envelope;
  b.peak = max(b.peak, envelope);
  b.evidence += unit(excess / cfg::reliableExcessPower);
  if (gate > 0.5f && elapsedMs - lastOnsetMs >= cfg::onsetSpacingMs &&
      envelope - previous > cfg::onsetRise * max(previous, tuning.noiseRms)) {
    ++b.onsets;
    lastOnsetMs = elapsedMs;
  }

  // Learn a continuous, volume-compensated typical level. Never turn up
  // gain during a gap. Seed from the first credible signal of each song.
  const float level = envelope * gain;
  if (gate > cfg::referenceLearnGate && ac > 0) {
    const float goal = constrain(level / cfg::nominalLevel,
                                 tuning.referenceMin, tuning.referenceMax);
    reference = learned ? approach(reference, goal, dtMs,
        goal > reference ? cfg::referenceRiseMs : cfg::referenceFallMs) : goal;
    learned = true;
  }
  const float ratio = level / reference;
  const float over = max(0.0f, ratio - cfg::knee);
  const float room = 1.0f - cfg::knee;
  normalized = gate * (min(ratio, cfg::knee) + room * over / (room + over));
}

void EqBlend::Bucket::add(const Bucket& other) {
  sum += other.sum;
  squares += other.squares;
  peak = max(peak, other.peak);
  evidence += other.evidence;
  samples += other.samples;
  onsets += other.onsets;
}

bool EqBlend::Input::evaluate(uint8_t latest) {
  Bucket all;
  for (const auto& part : history) all.add(part);
  const Bucket& recent = history[latest];
  const float count = max(1.0f, static_cast<float>(all.samples));
  const float average = all.sum / count;
  const float deviation = sqrtf(max(0.0f, all.squares / count - average * average));
  const float scale = max(average, 0.001f);
  const float variation = unit(deviation / scale / cfg::variationScale);
  const float contrast = unit((all.peak - average) / scale / cfg::contrastScale);
  const float seconds = cfg::evaluationMs * 0.001f;
  const float rate = all.onsets / (seconds * cfg::evaluationBuckets);
  const float onsets = unit(rate / cfg::usefulOnsetsPerSecond) *
                       unit(cfg::excessiveOnsetsPerSecond / max(rate, 0.001f));
  score = unit((all.evidence / count) * (cfg::variationWeight * variation +
               cfg::contrastWeight * contrast + cfg::onsetWeight * onsets));
  // Do not make decisions from a previously loud bucket during silence.
  return recent.samples && recent.evidence >= cfg::minimumEvidence * recent.samples;
}

void EqBlend::evaluate() {
  const bool active0 = bass_.evaluate(bucket_);
  const bool active2 = wide_.evaluate(bucket_);
  bucket_ = (bucket_ + 1) % cfg::evaluationBuckets;
  bass_.history[bucket_] = {};
  wide_.history[bucket_] = {};
  verboseDue_ = cfg::logVerbose;
  // Keep scores fresh for diagnostics, but only start a fade that can
  // finish during the opening selection window.
  if (mixLocked_ || elapsedMs_ > cfg::mixLockMs - cfg::transitionMs) return;
  if ((!active0 && !active2) || elapsedMs_ < 2 * cfg::evaluationMs) {
    votes_ = 0;
    return;
  }

  const float delta = bass_.score - wide_.score;
  Preference next = preference_;
  if (active0 && delta >= cfg::preferMargin && bass_.score >= cfg::minimumScore) {
    next = Preference::Bass;
  } else if (active2 && -delta >= cfg::preferMargin && wide_.score >= cfg::minimumScore) {
    next = Preference::Wideband;
  } else if (fabsf(delta) <= cfg::balanceMargin ||
             max(bass_.score, wide_.score) < cfg::minimumScore) {
    next = Preference::Balanced;
  }
  if (next == preference_) {
    votes_ = 0;
    return;
  }
  if (candidate_ != next) {
    candidate_ = next;
    votes_ = 0;
  }
  if (++votes_ < cfg::consecutiveVotes ||
      elapsedMs_ - decisionMs_ < cfg::minimumPreferenceMs) return;

  previous_ = preference_;
  preference_ = next;
  votes_ = 0;
  decisionMs_ = elapsedMs_;
  from_ = current_;
  target_ = next == Preference::Bass ? cfg::preferBassA0 :
            next == Preference::Wideband ? cfg::preferWidebandA0 : cfg::balancedA0;
  // A tempo record may still be in flight. Finish it before formatting
  // this decision into the same fixed-size transmit buffer.
  decisionPending_ = cfg::logPreferences;
}

void EqBlend::prepareChange() {
  if (mixPending_) {
    mixPending_ = false;
    const unsigned bassPercent = static_cast<unsigned>(current_ * 100.0f + 0.5f);
    Line out(line_, sizeof(line_));
    out.print(mixLocked_ ? "EQ_MIX_LOCKED,elapsed_ms=" : "EQ_MIX,elapsed_ms=");
    out.print(mixMs_);
    out.print(",A0=");
    out.print(bassPercent);
    out.print("%,A2=");
    out.print(100U - bassPercent);
    out.println('%');
    length_ = out.length;
    offset_ = 0;
    return;
  }
  decisionPending_ = false;
  report(previous_, preference_ == Preference::Bass ? "A0_STRONGER_DYNAMICS" :
                    preference_ == Preference::Wideband ? "A2_STRONGER_DYNAMICS" :
                    "COMPARABLE_DYNAMICS");
}

float EqBlend::process(uint32_t sampleUs, bool playing, float compensation,
                       float mean0, float rms0, float mean2, float rms2, float display,
                       MusicAnalysis& music) {
  const uint32_t dtUs = sampleUs - lastUs_;
  lastUs_ = sampleUs;
  const float dt = constrain(dtUs * 0.001f, 1.0f, 250.0f);
  if (playing) {
    elapsedMs_ += dtUs / 1000;
    remainderUs_ += dtUs % 1000;
    elapsedMs_ += remainderUs_ / 1000;
    remainderUs_ %= 1000;
    idleMs_ = 0;
  } else if (idleMs_ < cfg::noiseSettleMs) {
    idleMs_ += dtUs / 1000;
  }
  const bool learn = idleMs_ >= cfg::noiseSettleMs;
  const uint32_t bassOnset = bass_.lastOnsetMs;
  const uint32_t wideOnset = wide_.lastOnsetMs;
  bass_.measure(cfg::bass, mean0, rms0, compensation, dt, playing, learn, elapsedMs_, bucket_);
  wide_.measure(cfg::wideband, mean2, rms2, compensation, dt, playing, learn, elapsedMs_, bucket_);
  if (playing && elapsedMs_ - evaluationMs_ >= cfg::evaluationMs) {
    evaluationMs_ = elapsedMs_;
    evaluate();
  }
  if (playing && !mixLocked_) {
    const float t = unit(float(elapsedMs_ - decisionMs_) / cfg::transitionMs);
    mixLocked_ = elapsedMs_ >= cfg::mixLockMs;
    // Confirm completed fades and announce the final mix once per song,
    // including songs that stayed balanced throughout the opening.
    if (mixLocked_ || (t >= 1.0f && current_ != target_)) {
      mixMs_ = elapsedMs_;
      mixPending_ = cfg::logPreferences;
    }
    current_ = t >= 1.0f ? target_ : from_ + t * (target_ - from_);
  }
  combined_ = current_ * bass_.normalized + (1.0f - current_) * wide_.normalized;
  if (!playing) {
    grid_.pause();
    targetUpdated_ = false;
    return 0;
  }
  const bool locked = grid_.bpm() > 0;
  const bool bassHit = bass_.lastOnsetMs != bassOnset;
  const bool wideHit = wide_.lastOnsetMs != wideOnset;
  targetUpdated_ = grid_.sample(elapsedMs_ * 1000U + remainderUs_,
                               bassHit, wideHit, combined_, display);
  music.valid = true;
  music.level = combined_;
  music.bassLevel = bass_.normalized;
  music.widebandLevel = wide_.normalized;
  music.bassMix = current_;
  music.mixLocked = mixLocked_;
  music.bpm = grid_.bpm();
  music.confidence = grid_.confidence();
  music.bassOnset |= bassHit;
  music.widebandOnset |= wideHit;
  music.subdivision |= targetUpdated_ && music.bpm > 0;
  if (cfg::logTempo && (locked != (grid_.bpm() > 0) ||
      elapsedMs_ - tempoReportMs_ >= cfg::tempoReportMs)) {
    tempoDue_ = true;
    tempoReportMs_ = elapsedMs_;
  }
  return grid_.level();
}

const char* EqBlend::name(Preference p) {
  return p == Preference::Bass ? "A0" : p == Preference::Wideband ? "A2" : "BALANCED";
}

void EqBlend::report(Preference previous, const char* reason) {
  if (!cfg::logPreferences) return;
  Line out(line_, sizeof(line_));
  out.print("EQ_BLEND,elapsed_ms=");
  out.print(decisionMs_);
  out.print(",previous=");
  out.print(name(previous));
  out.print(",new=");
  out.print(name(preference_));
  out.field(",A0_weight=", target_);
  out.field(",A2_weight=", 1.0f - target_);
  out.field(",A0_score=", bass_.score);
  out.field(",A2_score=", wide_.score);
  out.print(",reason=");
  out.println(reason);
  length_ = out.length;
  offset_ = 0;
}

void EqBlend::serviceLog(float display) {
  if ((decisionPending_ || mixPending_) && offset_ == length_) {
    prepareChange();
  } else if (cfg::logTempo && tempoDue_ && offset_ == length_) {
    tempoDue_ = false;
    Line out(line_, sizeof(line_));
    out.print("EQ_TEMPO,elapsed_ms=");
    out.print(elapsedMs_);
    out.field(",bpm=", grid_.bpm());
    out.field(",confidence=", grid_.confidence());
    out.print(",source=");
    out.print(grid_.source());
    out.field(",step_ms=", grid_.stepUs() * 0.001f);
    out.field(",display=", display);
    out.println();
    length_ = out.length;
    offset_ = 0;
  } else if (cfg::logVerbose && verboseDue_ && offset_ == length_) {
    verboseDue_ = false;
    Line out(line_, sizeof(line_));
    out.print("EQ_LEVEL,elapsed_ms=");
    out.print(elapsedMs_);
    out.field(",A0_rms=", bass_.rms);
    out.field(",A2_rms=", wide_.rms);
    out.field(",A0_norm=", bass_.normalized);
    out.field(",A2_norm=", wide_.normalized);
    out.field(",A0_score=", bass_.score);
    out.field(",A2_score=", wide_.score);
    out.field(",A0_weight=", current_);
    out.field(",A2_weight=", 1.0f - current_);
    out.field(",combined=", combined_);
    out.field(",display=", display);
    out.println();
    length_ = out.length;
    offset_ = 0;
  }
  // The R4 UART waits for each write. Limit normal work to ~1.4 ms/frame.
  if (offset_ < length_) {
    const uint8_t count = min<int>(16, length_ - offset_);
    offset_ += Serial.write(reinterpret_cast<uint8_t*>(line_ + offset_), count);
  }
}

void EqBlend::finishLog() {
  // Complete a partial record before handing the console to a diagnostic.
  while (offset_ < length_ || decisionPending_ || mixPending_) {
    if (offset_ == length_) prepareChange();
    Serial.write(reinterpret_cast<uint8_t*>(line_ + offset_), length_ - offset_);
    offset_ = length_;
  }
  verboseDue_ = tempoDue_ = false;
}
