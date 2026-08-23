#include "patterns/audio_level_meter_pattern.h"

AudioLevelMeterPattern::AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask)
    : analogPin_(analogPin), barMask_(barMask) {}

void AudioLevelMeterPattern::begin(LedPanel& panel, const VisualContext&) {
  dcEstimate_ = 512.0f;
  envelope_ = 0.0f;
  peak_ = 80.0f;
  lastBeatValue_ = 0.0f;
  lastSampleUs_ = micros();
  lastBeatMs_ = 0;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    maximumHeight_[bar] = LedConfig::ledsPerBar;
    if (barMask_ & (1U << bar)) panel.fillBar(bar, CRGB::Black);
  }
}

bool AudioLevelMeterPattern::update(LedPanel& panel, const VisualContext& context) {
  const uint32_t nowUs = micros();
  if (nowUs - lastSampleUs_ < 200UL) return false;
  lastSampleUs_ = nowUs;

  float centered = static_cast<float>(analogRead(analogPin_));
  dcEstimate_ += 0.0025f * (centered - dcEstimate_);
  centered = abs(centered - dcEstimate_);
  if (centered < 3.0f) centered = 0.0f;

  const float response = centered > envelope_ ? 0.50f : 0.06f;
  envelope_ += response * (centered - envelope_);
  if (envelope_ > peak_) peak_ = envelope_;
  else peak_ = max(8.0f, peak_ * 0.9975f);

  float normalized = constrain(envelope_ / peak_, 0.0f, 2.0f);
  const bool beatAllowed = context.nowMs - lastBeatMs_ > 140;
  if (beatAllowed && normalized >= 0.16f && lastBeatValue_ < 0.16f) {
    lastBeatMs_ = context.nowMs;
    for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
      maximumHeight_[bar] = random(30, 61);
    }
  }
  lastBeatValue_ = normalized;

  normalized = max(0.0f, normalized - 0.008f) * 28.0f;
  normalized = min(1.0f, normalized);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    if (!(barMask_ & (1U << bar))) continue;
    const uint16_t height = static_cast<uint16_t>(normalized * maximumHeight_[bar] + 0.5f);
    for (uint16_t position = 0; position < LedConfig::ledsPerBar; ++position) {
      panel.setBarPixel(bar, position,
                        position < height ? colorForHeight(position) : CRGB::Black);
    }
  }
  return false;
}

CRGB AudioLevelMeterPattern::colorForHeight(uint16_t position) const {
  if (position < 16) return CRGB(0, 255, 0);
  if (position < 30) return CRGB(255, 160, 0);
  if (position < 42) return CRGB(255, 0, 0);
  if (position < 52) return CRGB(140, 0, 255);
  return CRGB(255, 0, 255);
}
