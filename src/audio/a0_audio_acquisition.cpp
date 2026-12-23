#include "audio/a0_audio_acquisition.h"

#include <Arduino.h>
#include "audio/dual_audio_capture.h"

#include "IRQManager.h"
#include "variant.h"

namespace {
constexpr uint16_t adcLowThreshold = 16;
constexpr uint16_t adcHighThreshold = 4079;

uint8_t adcChannelForPin(uint8_t pin) {
  const auto cfg = getPinCfgs(pin, PIN_CFG_REQ_ADC);
  if (cfg[0] == 0 || !IS_PIN_ANALOG(cfg[0])) return 0xFF;
  return static_cast<uint8_t>(GET_CHANNEL(cfg[0]));
}

uint16_t nativeToTenBit(uint16_t raw) {
  // A1 retains the volume slider scale. Both audio inputs stay
  // native 12-bit and do not pass through this conversion.
  return static_cast<uint16_t>((static_cast<uint32_t>(raw) + 2U) >> 2U);
}
}  // namespace

A0AudioAcquisition::A0AudioAcquisition()
    : adc_(0, &A0AudioAcquisition::adcCallback, this) {}

bool A0AudioAcquisition::begin(uint8_t audioPin, uint8_t volumePin,
                               uint8_t widebandPin, bool announce) {
  if (active_) return true;

  audioChannel_ = adcChannelForPin(audioPin);
  volumeChannel_ = adcChannelForPin(volumePin);
  widebandChannel_ = adcChannelForPin(widebandPin);
  if (audioChannel_ >= 32 || volumeChannel_ >= 32 ||
      widebandChannel_ >= 32) {
    Serial.println(F("A0_ACQ_INIT,FAIL,invalid_adc_channel"));
    return false;
  }

  pinPeripheral(digitalPinToBspPin(audioPin),
                static_cast<uint32_t>(IOPORT_CFG_ANALOG_ENABLE));
  pinPeripheral(digitalPinToBspPin(volumePin),
                static_cast<uint32_t>(IOPORT_CFG_ANALOG_ENABLE));
  pinPeripheral(digitalPinToBspPin(widebandPin),
                static_cast<uint32_t>(IOPORT_CFG_ANALOG_ENABLE));

  adc_.channel_cfg.scan_mask = (1UL << audioChannel_) |
                               (1UL << volumeChannel_) |
                               (1UL << widebandChannel_);
  adc_.cfg.mode = ADC_MODE_SINGLE_SCAN;
  adc_.cfg.trigger = ADC_TRIGGER_SOFTWARE;
  // ADC_Container's Arduino-core constructor selects the MCU's maximum
  // resolution (14 bits on the UNO R4) when that resolution is available.
  // Both music modes use 12-bit samples, so override that default before
  // opening/configuring the private controller. R_ADC_Read() then returns
  // right-aligned values in the documented 0..4095 domain; no per-sample
  // rescaling is applied to A0.
  adc_.cfg.resolution = ADC_RESOLUTION_12_BIT;
  adc_.cfg.alignment = ADC_ALIGNMENT_RIGHT;

  if (!adcIrqConfigured_) {
    if (!IRQManager::getInstance().addADCScanEnd(&adc_)) {
      Serial.println(F("A0_ACQ_INIT,FAIL,adc_irq"));
      return false;
    }
    adcIrqConfigured_ = true;
  }

  if (!adcOpen_) {
    const fsp_err_t adcOpenResult =
        R_ADC_Open(&adc_.ctrl, &adc_.cfg);
    // The Arduino core's analogRead() controller is a separate static ADC
    // instance. Do not accept an already-open result for this private
    // controller: scan configuration on an unopened/foreign instance would
    // be unsafe and would make the failure appear intermittent.
    if (adcOpenResult != FSP_SUCCESS) {
      Serial.print(F("A0_ACQ_INIT,FAIL,adc_open,"));
      Serial.println(static_cast<int>(adcOpenResult));
      return false;
    }
    if (R_ADC_ScanCfg(&adc_.ctrl, &adc_.channel_cfg) != FSP_SUCCESS) {
      Serial.println(F("A0_ACQ_INIT,FAIL,adc_scan_cfg"));
      R_ADC_Close(&adc_.ctrl);
      return false;
    }
    adcOpen_ = true;
  } else if (R_ADC_ScanCfg(&adc_.ctrl, &adc_.channel_cfg) != FSP_SUCCESS) {
    Serial.println(F("A0_ACQ_INIT,FAIL,adc_scan_cfg_reopen"));
    return false;
  }

  if (!timerConfigured_) {
    timerChannel_ = FspTimer::get_available_timer(timerType_);
    if (timerChannel_ < 0 ||
        !timer_.begin(TIMER_MODE_PERIODIC, timerType_,
                      static_cast<uint8_t>(timerChannel_),
                      static_cast<float>(targetSampleRateHz), 50.0f,
                      &A0AudioAcquisition::timerCallback, this) ||
        !timer_.setup_overflow_irq(8)) {
      Serial.println(F("A0_ACQ_INIT,FAIL,timer"));
      R_ADC_Close(&adc_.ctrl);
      adcOpen_ = false;
      return false;
    }
    timerConfigured_ = true;
  }

  totalSamples_ = 0;
  timerTicks_ = 0;
  droppedTimerTicks_ = 0;
  droppedWindows_ = 0;
  incompleteWindows_ = 0;
  publishedWindows_ = 0;
  completedWindowSequence_ = 0;
  scanReadErrors_ = 0;
  latestAudioNative_ = 0;
  latestVolumeNative_ = 0;
  latestWidebandNative_ = 0;
  maximumGapUs_ = 0;
  rawSampleWrite_ = 0;
  rawSampleRead_ = 0;
  rawSampleSequence_ = 0;
  rawSampleTapDrops_ = 0;
  adcBusy_ = false;
  windowHead_ = windowCount_ = 0;
  volumeReady_ = false;
  widebandReady_ = false;
  resetWindow(0);

  if (!timer_.open() || !timer_.start()) {
    Serial.println(F("A0_ACQ_INIT,FAIL,timer_start"));
    R_ADC_Close(&adc_.ctrl);
    adcOpen_ = false;
    return false;
  }

  active_ = true;
  initialized_ = true;
  if (!announce) return true;
  Serial.print(F("A0_ACQ_INIT,OK,target_hz,"));
  Serial.print(targetSampleRateHz);
  Serial.print(F(",window_ms,"));
  Serial.print(measurementWindowMs);
  Serial.print(F(",native_bits,"));
  Serial.print(nativeResolutionBits);
  Serial.print(F(",native_full_scale,"));
  Serial.print(nativeFullScale);
  Serial.print(F(",adc_alignment,right,reference,avcc0_avss0,sample_hold_states,24"));
  Serial.print(F(",channels,"));
  Serial.print(audioChannel_);
  Serial.print(F(","));
  Serial.print(volumeChannel_);
  Serial.print(F(","));
  Serial.println(widebandChannel_);
  return true;
}

void A0AudioAcquisition::stop(bool announce) {
  if (!initialized_) return;
  active_ = false;
  adcBusy_ = false;
  if (timerConfigured_) {
    timer_.stop();
    timer_.close();
  }
  if (adcOpen_) {
    R_ADC_Close(&adc_.ctrl);
    adcOpen_ = false;
  }
  windowHead_ = windowCount_ = 0;
  if (announce) Serial.println(F("A0_ACQ_STOP"));
}

void A0AudioAcquisition::discardWindows() {
  noInterrupts();
  windowCount_ = 0;
  currentWindow_.sampleCount = 0;
  interrupts();
}

bool A0AudioAcquisition::consumeWindow(Window& window) {
  if (!windowCount_) return false;
  noInterrupts();
  copyWindow(window, completed_[windowHead_]);
  windowHead_ = (windowHead_ + 1) % windowCapacity;
  --windowCount_;
  interrupts();
  return true;
}

void A0AudioAcquisition::setRawSampleTap(RawSample* storage) {
  noInterrupts();
  rawSampleRing_ = storage;
  rawSampleWrite_ = 0;
  rawSampleRead_ = 0;
  rawSampleSequence_ = 0;
  rawSampleTapDrops_ = 0;
  interrupts();
}

bool A0AudioAcquisition::consumeRawSample(RawSample& sample) {
  noInterrupts();
  if (rawSampleRead_ == rawSampleWrite_) {
    interrupts();
    return false;
  }
  sample = rawSampleRing_[rawSampleRead_];
  rawSampleRead_ = static_cast<uint16_t>(
      (rawSampleRead_ + 1U) % rawSampleRingCapacity);
  interrupts();
  return true;
}

void A0AudioAcquisition::copyWindow(volatile Window& destination,
                                    const volatile Window& source) {
  destination.firstSampleUs = source.firstSampleUs;
  destination.sequence = source.sequence;
  destination.lastSampleUs = source.lastSampleUs;
  destination.sampleCount = source.sampleCount;
  destination.maxGapUs = source.maxGapUs;
  destination.minAdc = source.minAdc;
  destination.maxAdc = source.maxAdc;
  destination.sumAdc = source.sumAdc;
  destination.sumAdcSquared = source.sumAdcSquared;
  destination.widebandSum = source.widebandSum;
  destination.widebandSumSquared = source.widebandSumSquared;
  destination.nearLowCount = source.nearLowCount;
  destination.nearHighCount = source.nearHighCount;
}

bool A0AudioAcquisition::volumeReading(uint16_t& reading) const {
  if (!volumeReady_) return false;
  noInterrupts();
  reading = latestVolume_;
  interrupts();
  return true;
}

void A0AudioAcquisition::setCapture(DualAudioCapture* capture) {
  noInterrupts();
  if (capture) scanStartedUs_ = capture->epochUs - 1;
  capture_ = capture;
  interrupts();
}

void A0AudioAcquisition::timerCallback(timer_callback_args_t* args) {
  if (args == nullptr || args->p_context == nullptr) return;
  static_cast<A0AudioAcquisition*>(const_cast<void*>(args->p_context))
      ->onTimerTick();
}

void A0AudioAcquisition::adcCallback(adc_callback_args_t* args) {
  if (args == nullptr || args->p_context == nullptr ||
      args->event != ADC_EVENT_SCAN_COMPLETE) {
    return;
  }
  static_cast<A0AudioAcquisition*>(const_cast<void*>(args->p_context))
      ->onAdcScanComplete();
}

void A0AudioAcquisition::onTimerTick() {
  ++timerTicks_;
  if (!active_ || adcBusy_) {
    ++droppedTimerTicks_;
    return;
  }
  adcBusy_ = true;
  if (capture_) scanStartedUs_ = micros();
  if (R_ADC_ScanStart(&adc_.ctrl) != FSP_SUCCESS) {
    adcBusy_ = false;
    ++scanReadErrors_;
    ++droppedTimerTicks_;
  }
}

void A0AudioAcquisition::onAdcScanComplete() {
  const uint32_t sampleUs = micros();
  uint16_t audioRaw = 0;
  uint16_t volumeRaw = 0;
  uint16_t widebandRaw = 0;
  if (R_ADC_Read(&adc_.ctrl, static_cast<adc_channel_t>(audioChannel_),
                 &audioRaw) != FSP_SUCCESS ||
      R_ADC_Read(&adc_.ctrl, static_cast<adc_channel_t>(volumeChannel_),
                 &volumeRaw) != FSP_SUCCESS ||
      R_ADC_Read(&adc_.ctrl, static_cast<adc_channel_t>(widebandChannel_),
                 &widebandRaw) != FSP_SUCCESS) {
    adcBusy_ = false;
    ++scanReadErrors_;
    ++droppedTimerTicks_;
    return;
  }
  adcBusy_ = false;

  const uint16_t sample = audioRaw;
  latestAudioNative_ = audioRaw;
  latestVolumeNative_ = volumeRaw;
  latestWidebandNative_ = widebandRaw;
  latestVolume_ = nativeToTenBit(volumeRaw);
  volumeReady_ = true;
  widebandReady_ = true;
  ++totalSamples_;

  DualAudioCapture* capture = capture_;
  if (capture && int32_t(scanStartedUs_ - capture->epochUs) >= 0) {
    capture->accept(sampleUs, sampleUs - scanStartedUs_, audioRaw, widebandRaw, volumeRaw);
  }

  if (RawSample* ring = rawSampleRing_) {
    const uint16_t nextWrite = static_cast<uint16_t>(
        (rawSampleWrite_ + 1U) % rawSampleRingCapacity);
    const uint32_t sequence = ++rawSampleSequence_;
    if (nextWrite == rawSampleRead_) {
      ++rawSampleTapDrops_;
    } else {
      ring[rawSampleWrite_].value = sample;
      ring[rawSampleWrite_].sequence = sequence;
      ring[rawSampleWrite_].timestampUs = sampleUs;
      rawSampleWrite_ = nextWrite;
    }
  }

  if (currentWindow_.sampleCount == 0) {
    resetWindow(sampleUs);
  } else if (sampleUs - currentWindow_.firstSampleUs >=
             measurementWindowMs * 1000UL) {
    publishWindow();
    resetWindow(sampleUs);
  }

  if (currentWindow_.sampleCount != 0) {
    const uint32_t gapUs = sampleUs - currentWindow_.lastSampleUs;
    currentWindow_.maxGapUs = max(currentWindow_.maxGapUs, gapUs);
    maximumGapUs_ = max(maximumGapUs_, gapUs);
  }
  ++currentWindow_.sampleCount;
  currentWindow_.lastSampleUs = sampleUs;
  currentWindow_.minAdc = min(currentWindow_.minAdc, sample);
  currentWindow_.maxAdc = max(currentWindow_.maxAdc, sample);
  currentWindow_.sumAdc += sample;
  currentWindow_.sumAdcSquared += static_cast<uint32_t>(sample) * sample;
  currentWindow_.widebandSum += widebandRaw;
  currentWindow_.widebandSumSquared += static_cast<uint32_t>(widebandRaw) * widebandRaw;
  if (sample <= adcLowThreshold) ++currentWindow_.nearLowCount;
  if (sample >= adcHighThreshold) ++currentWindow_.nearHighCount;
}

void A0AudioAcquisition::resetWindow(uint32_t firstSampleUs) {
  currentWindow_.sequence = 0;
  currentWindow_.firstSampleUs = firstSampleUs;
  currentWindow_.lastSampleUs = firstSampleUs;
  currentWindow_.sampleCount = 0;
  currentWindow_.maxGapUs = 0;
  currentWindow_.minAdc = nativeFullScale;
  currentWindow_.maxAdc = 0;
  currentWindow_.sumAdc = 0;
  currentWindow_.sumAdcSquared = 0;
  currentWindow_.widebandSum = 0;
  currentWindow_.widebandSumSquared = 0;
  currentWindow_.nearLowCount = 0;
  currentWindow_.nearHighCount = 0;
}

void A0AudioAcquisition::publishWindow() {
  currentWindow_.sequence = ++completedWindowSequence_;
  if (currentWindow_.sampleCount < minimumValidSamplesPerWindow) {
    ++incompleteWindows_;
    return;
  }
  if (windowCount_ == windowCapacity) {
    ++droppedWindows_;
    windowHead_ = (windowHead_ + 1) % windowCapacity;
    --windowCount_;
  }
  const uint8_t index = (windowHead_ + windowCount_) % windowCapacity;
  copyWindow(completed_[index], currentWindow_);
  ++windowCount_;
  ++publishedWindows_;
}
