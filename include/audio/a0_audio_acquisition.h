#pragma once

#include <stdint.h>

#include "FspTimer.h"
#include "analog.h"

// App 1's A0 acquisition layer. The timer interrupt only starts an ADC scan;
// it never calls analogRead(). The ADC scan-complete interrupt reads the
// already-converted registers and updates streaming, fixed-size accumulators.
class A0AudioAcquisition final {
 public:
  static constexpr uint16_t targetSampleRateHz = 4000;
  static constexpr uint16_t measurementWindowMs = 20;
  static constexpr uint16_t expectedSamplesPerWindow =
      targetSampleRateHz * measurementWindowMs / 1000;
  static constexpr uint16_t minimumValidSamplesPerWindow =
      expectedSamplesPerWindow * 3 / 4;
  static constexpr uint8_t nativeResolutionBits = 12;
  static constexpr uint16_t nativeFullScale = 4095;

  struct Window {
    uint32_t sequence = 0;
    uint32_t firstSampleUs = 0;
    uint32_t lastSampleUs = 0;
    uint32_t sampleCount = 0;
    uint32_t timerTickCount = 0;
    uint32_t droppedTimerTicks = 0;
    uint32_t minGapUs = 0;
    uint32_t maxGapUs = 0;
    uint16_t minAdc = nativeFullScale;
    uint16_t maxAdc = 0;
    // At 80 samples/window, 80 * 4095^2 is below UINT32_MAX. Keeping these
    // accumulators 32-bit avoids software 64-bit arithmetic in the ADC ISR.
    uint32_t sumAdc = 0;
    uint32_t sumAdcSquared = 0;
    uint32_t nearLowCount = 0;
    uint32_t nearHighCount = 0;
  };

  struct RawSample {
    uint16_t value = 0;
    uint32_t sequence = 0;
    uint32_t timestampUs = 0;
  };

  // 64 entries is 16 ms at 4 kHz. The consumer drains this every render
  // update; overruns are counted and become explicit analysis gaps.
  static constexpr uint16_t rawSampleRingCapacity = 64;

  A0AudioAcquisition();

  bool begin(uint8_t audioPin, uint8_t volumePin, uint8_t voltagePin);
  void stop();

  bool active() const { return active_; }
  bool initialized() const { return initialized_; }

  // Copies the newest completed 20 ms window. If the main loop did not
  // consume the previous window before another completed, droppedWindows()
  // is incremented and only the newest window is retained.
  bool consumeWindow(Window& window);

  // Optional single-producer/single-consumer tap for diagnostic analysis.
  // It is completely bypassed in the normal App 1 path.
  void setRawSampleTapEnabled(bool enabled);
  bool consumeRawSample(RawSample& sample);
  bool rawSampleTapEnabled() const { return rawSampleTapEnabled_; }
  uint32_t rawSampleTapDrops() const { return rawSampleTapDrops_; }

  bool volumeReading(uint16_t& reading) const;
  bool voltageReading(uint16_t& reading) const;
  uint16_t latestAudioNative() const { return latestAudioNative_; }
  uint16_t latestVolumeNative() const { return latestVolumeNative_; }
  uint16_t latestVoltageNative() const { return latestVoltageNative_; }
  uint32_t scanReadErrors() const { return scanReadErrors_; }

  uint32_t totalSamples() const { return totalSamples_; }
  uint32_t timerTicks() const { return timerTicks_; }
  uint32_t droppedTimerTicks() const { return droppedTimerTicks_; }
  uint32_t droppedWindows() const { return droppedWindows_; }
  uint32_t incompleteWindows() const { return incompleteWindows_; }
  uint32_t publishedWindows() const { return publishedWindows_; }
  uint32_t maximumGapUs() const { return maximumGapUs_; }

 private:
  static void timerCallback(timer_callback_args_t* args);
  static void adcCallback(adc_callback_args_t* args);

  void onTimerTick();
  void onAdcScanComplete();
  void resetWindow(uint32_t firstSampleUs);
  void publishWindow(uint32_t nowUs);
  static void copyWindow(Window& destination, const volatile Window& source);

  ADC_Container adc_;
  FspTimer timer_;
  uint8_t audioChannel_ = 0;
  uint8_t volumeChannel_ = 0;
  uint8_t voltageChannel_ = 0;
  uint8_t timerType_ = GPT_TIMER;
  int8_t timerChannel_ = -1;
  bool initialized_ = false;
  bool active_ = false;
  bool adcOpen_ = false;
  bool timerConfigured_ = false;
  bool adcIrqConfigured_ = false;
  volatile bool adcBusy_ = false;
  volatile bool completedWindowReady_ = false;
  volatile bool volumeReady_ = false;
  volatile bool voltageReady_ = false;
  volatile uint16_t latestVolume_ = 0;
  volatile uint16_t latestVoltage_ = 0;
  volatile uint16_t latestAudioNative_ = 0;
  volatile uint16_t latestVolumeNative_ = 0;
  volatile uint16_t latestVoltageNative_ = 0;
  volatile uint32_t totalSamples_ = 0;
  volatile uint32_t timerTicks_ = 0;
  volatile uint32_t droppedTimerTicks_ = 0;
  volatile uint32_t droppedWindows_ = 0;
  volatile uint32_t incompleteWindows_ = 0;
  volatile uint32_t publishedWindows_ = 0;
  volatile uint32_t completedWindowSequence_ = 0;
  volatile uint32_t scanReadErrors_ = 0;
  volatile uint32_t maximumGapUs_ = 0;
  volatile Window currentWindow_;
  volatile Window completedWindow_;
  volatile bool rawSampleTapEnabled_ = false;
  volatile uint16_t rawSampleWrite_ = 0;
  volatile uint16_t rawSampleRead_ = 0;
  volatile uint32_t rawSampleSequence_ = 0;
  volatile uint32_t rawSampleTapDrops_ = 0;
  RawSample rawSampleRing_[rawSampleRingCapacity] = {};
};
