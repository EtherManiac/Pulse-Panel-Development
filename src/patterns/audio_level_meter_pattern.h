#pragma once
#include "patterns/pattern.h"
#include "audio/a0_audio_acquisition.h"

// Migrated from LED_CONTROLLER_copy_EQ. It is an amplitude/envelope meter,
// not a frequency-band equalizer, so the new name describes its behavior.
class AudioLevelMeterPattern final : public Pattern {
 public:
  explicit AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
  void startDiagnostics();
  void stopDiagnostics();
  void resetDiagnostics();
  void reportDiagnostics(uint32_t nowMs, bool playbackPlaying,
                         bool playbackPaused, bool overlayActive);
  void reportAcquisitionStatus(uint32_t nowMs) const;
  bool diagnosticsEnabled() const;
  void recordFrameTiming(uint32_t frameDurationUs);
  void setDiagnosticTestContext(uint8_t stage, uint8_t attenuation);
  void setEnvelopeTraceEnabled(bool enabled);
  bool envelopeTraceEnabled() const;
  bool startAcquisition(uint8_t volumePin, uint8_t voltagePin);
  void stopAcquisition();
  bool acquisitionActive() const;
  bool volumeSliderReading(uint16_t& reading) const;
  bool voltageMonitorReading(uint16_t& reading) const;
 private:
  void recordSample(uint16_t sample, uint32_t sampleUs);
  void recordAcquisitionWindow(const A0AudioAcquisition::Window& window,
                               float rawRms, float compensatedRms,
                               float envelope);
  float applyNoiseCompensation(float rmsAc, bool playbackPlaying);
  float updateEnvelope(float compensatedRms, uint32_t sampleUs);
  void resetEnvelopeCalibration();
  void updateNoiseFloor(float rawRms, uint32_t sampleUs,
                        bool playbackPlaying);
  void writeEnvelopeTraceHeader();
  void writeEnvelopeTraceLine(const A0AudioAcquisition::Window& window,
                              float rawRms, float compensatedRms,
                              float envelope);
  void updateDisplayFromAmplitude(LedPanel& panel, const VisualContext& context,
                                  float amplitude);
  void recordRuntimeState(uint32_t nowMs, bool playbackPlaying,
                          bool playbackPaused, bool overlayActive);
  void resetDiagnosticWindow(uint32_t nowMs);
  bool writeDiagnosticLine(const char* line);
  void writeDiagnosticHeader();
  CRGB colorForHeight(uint16_t position) const;
  uint8_t analogPin_;
  uint8_t barMask_;
  A0AudioAcquisition acquisition_;
  float dcEstimate_ = 2048.0f;
  float envelope_ = 0.0f;
  float displayEnvelope_ = 0.0f;
  float peak_ = 64.0f;
  float noiseFloorRms_ = 0.0f;
  bool noiseBaselineInitialized_ = false;
  static constexpr uint8_t noiseCalibrationCapacity = 64;
  uint16_t noiseCalibrationRms_[noiseCalibrationCapacity] = {};
  uint8_t noiseCalibrationCount_ = 0;
  uint32_t noiseCalibrationStartUs_ = 0;
  bool noiseCalibrationLocked_ = false;
  bool envelopeHasTimestamp_ = false;
  uint32_t envelopeLastSampleUs_ = 0;
  float lastBeatValue_ = 0.0f;
  uint32_t lastSampleUs_ = 0;
  uint32_t lastBeatMs_ = 0;
  uint8_t maximumHeight_[LedConfig::barCount] = {60, 60, 60, 60, 60};

  bool diagnosticsEnabled_ = false;
  bool diagnosticsHeaderPending_ = false;
  size_t diagnosticsHeaderOffset_ = 0;
  uint32_t diagnosticsStartedMs_ = 0;
  uint32_t diagnosticsStartedUs_ = 0;
  uint32_t diagnosticsWindowStartedMs_ = 0;
  uint32_t diagnosticsLastSampleUs_ = 0;
  bool diagnosticsHasLastSample_ = false;
  uint32_t diagnosticsAcceptedSamples_ = 0;
  uint32_t diagnosticsGapCount_ = 0;
  uint64_t diagnosticsGapSumUs_ = 0;
  uint32_t diagnosticsMaxGapUs_ = 0;
  uint16_t diagnosticsMinAdc_ = A0AudioAcquisition::nativeFullScale;
  uint16_t diagnosticsMaxAdc_ = 0;
  uint64_t diagnosticsSumAdc_ = 0;
  uint64_t diagnosticsSumAdcSquared_ = 0;
  uint64_t diagnosticsSumAbsDistance_ = 0;
  uint32_t diagnosticsNearLowCount_ = 0;
  uint32_t diagnosticsNearHighCount_ = 0;
  uint32_t diagnosticsSaturatedCount_ = 0;
  uint32_t diagnosticsDisplayCount_ = 0;
  uint32_t diagnosticsSaturatedDisplayCount_ = 0;
  uint32_t diagnosticsTransientCount_ = 0;
  uint32_t diagnosticsFrameCount_ = 0;
  uint32_t diagnosticsMaxFrameUs_ = 0;
  uint32_t diagnosticsDroppedRows_ = 0;
  uint32_t diagnosticsPlayingMs_ = 0;
  uint32_t diagnosticsPausedMs_ = 0;
  uint32_t diagnosticsStoppedMs_ = 0;
  uint32_t diagnosticsOverlayMs_ = 0;
  uint32_t diagnosticsLastRuntimeMs_ = 0;
  bool diagnosticsRuntimeInitialized_ = false;
  bool diagnosticsLastPlaying_ = false;
  bool diagnosticsLastPaused_ = false;
  bool diagnosticsLastOverlay_ = false;
  uint8_t diagnosticsTestStage_ = 0;
  uint8_t diagnosticsVolumeAttenuation_ = 255;
  uint32_t diagnosticsAcquisitionStartSamples_ = 0;
  float diagnosticsCompensatedSum_ = 0.0f;
  float diagnosticsEnvelopeSum_ = 0.0f;
  float diagnosticsEnvelopeMin_ = 0.0f;
  float diagnosticsEnvelopeMax_ = 0.0f;
  uint32_t diagnosticsEnvelopeWindows_ = 0;
  uint32_t diagnosticsEnvelopeZeroWindows_ = 0;
  uint32_t diagnosticsMissingEnvelopeWindows_ = 0;
  uint32_t diagnosticsLastEnvelopeSequence_ = 0;
  bool diagnosticsHasEnvelopeSequence_ = false;
  bool envelopeTraceEnabled_ = false;
  bool envelopeTraceHeaderPending_ = false;
  uint32_t envelopeTraceRows_ = 0;
  uint32_t envelopeTraceDroppedRows_ = 0;
};
