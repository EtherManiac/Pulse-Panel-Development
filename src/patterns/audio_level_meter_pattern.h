#pragma once
#include "patterns/pattern.h"
#include "audio/a0_audio_acquisition.h"
#include "audio/a0_band_analysis.h"
#include "audio/eq_blend.h"

// Migrated from LED_CONTROLLER_copy_EQ. It is an amplitude/envelope meter,
// not a frequency-band equalizer, so the new name describes its behavior.
class AudioLevelMeterPattern final : public Pattern {
 public:
  explicit AudioLevelMeterPattern(uint8_t analogPin, uint8_t barMask = 0x1F);
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;
  void setDisplayPaused(bool paused, uint32_t nowMs);
  // Playlist advances the same meter for the whole track and draws it only
  // when selected. Neither call starts a new song or changes the palette.
  bool analyze(const VisualContext& context);
  void drawBars(LedPanel& panel) const;
  const MusicAnalysis& music() const { return music_; }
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
  void setBandAnalysisEnabled(bool enabled);
  bool bandAnalysisEnabled() const;
  void setBandTraceEnabled(bool enabled);
  bool bandTraceEnabled() const;
  void reportBandAnalysisStatus() const;
  void setAppliedAttenuation(uint8_t attenuation);
  void resetTrackNormalization();
  void finishBlendLog();
  void initializePalette();
  void selectNewTrackPalette();
  bool startAcquisition(uint8_t volumePin, uint8_t widebandPin);
  void stopAcquisition();
  bool acquisitionActive() const;
  bool volumeSliderReading(uint16_t& reading) const;
  friend class AudioBandDiagnostic;
  friend class GhSync;
  static float windowRms(uint32_t sum, uint32_t squares, uint16_t count);
 private:
  void recordSample(uint16_t sample, uint32_t sampleUs);
  void recordAcquisitionWindow(const A0AudioAcquisition::Window& window,
                               float rawRms, float compensatedRms,
                               float envelope, float volumeEnvelope,
                               float normalized);
  float applyNoiseCompensation(float rmsAc, bool playbackPlaying);
  float updateEnvelope(float compensatedRms, uint32_t sampleUs);
  void resetEnvelopeCalibration();
  void clearTrackNormalization();
  void updateNoiseFloor(float rawRms, uint32_t sampleUs,
                        bool playbackPlaying);
  void updateVolumeCompensation(uint8_t attenuation);
  float updateVolumeEnvelope(float compensatedRms, uint32_t sampleUs);
  void learnTrackReference(float volumeEnvelope, uint32_t sampleUs,
                           bool playbackPlaying);
  void writeEnvelopeTraceHeader();
  void writeEnvelopeTraceLine(const A0AudioAcquisition::Window& window,
                              float rawRms, float compensatedRms,
                              float envelope, float volumeEnvelope,
                              float normalized);
  void updateDisplayFromAmplitude(const VisualContext& context, float amplitude);
  void drawBarHeights(LedPanel& panel, const float* heights, float scale) const;
  void resetVisualMotion();
  void updateAudioDerivative(float normalized, uint32_t sampleUs,
                             bool valid);
  void redistributeWeightTargets();
  void resetChannelDistribution();
  void recordRuntimeState(uint32_t nowMs, bool playbackPlaying,
                          bool playbackPaused, bool overlayActive);
  void resetDiagnosticWindow(uint32_t nowMs);
  void processBandSamples(bool playbackPlaying);
  void resetBandDiagnosticState();
  void writeBandTraceHeader();
  void writeBandTraceLine(const A0BandAnalysis::Window& window,
                          const uint16_t* noise, const uint16_t* compensated,
                          const int16_t* snr, uint8_t validMask);
  void reportBandSummary(uint32_t elapsedMs);
  void reportVisualSummary(uint32_t elapsedMs);
  bool writeDiagnosticLine(const char* line);
  void writeDiagnosticHeader();
  CRGB colorForHeight(uint16_t position) const;
  CRGB paletteColor(uint16_t position) const;
  uint8_t analogPin_;
  uint8_t barMask_;
  A0AudioAcquisition acquisition_;
  MusicAnalysis music_;
  // Legacy 'e' traces and adaptive playback are mutually exclusive. The
  // 't' test leaves the blend alive and uses its own paired capture.
  struct TraceStorage {
    A0AudioAcquisition::RawSample samples[A0AudioAcquisition::rawSampleRingCapacity];
  };
  static_assert(sizeof(EqBlend) <= sizeof(TraceStorage), "Check Equalizer RAM budget");
  union {
    EqBlend blend_;
    TraceStorage trace_;
  };
  bool bandTestActive_ = false;
  float dcEstimate_ = 2048.0f;
  float envelope_ = 0.0f;
  float displayEnvelope_ = 0.0f;
  float volumeEnvelope_ = 0.0f;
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
  bool volumeEnvelopeHasTimestamp_ = false;
  uint32_t volumeEnvelopeLastSampleUs_ = 0;
  uint8_t appliedAttenuation_ = 36;
  float volumeCompensationFactor_ = 1.0f;
  static constexpr uint8_t normalizationReferenceAttenuation = 36;
  static constexpr float maximumCompensationFactor = 4.0f;
  // 128 counts was high enough to prevent quiet but valid songs from ever
  // reaching useful display height. The noise-margin gate still rejects
  // noise; this floor only prevents the startup/reference clamp from
  // suppressing low-level tracks.
  static constexpr uint16_t normalizationStartupReference = 24;
  static constexpr uint16_t normalizationMaximumReference = 8191;
  static constexpr uint8_t normalizationHistogramBins = 64;
  // 4:1 decimation of 20 ms windows gives about 5.1 seconds of active
  // history. This intentionally follows song-level loudness changes rather
  // than holding a conservative reference for most of a track.
  static constexpr uint16_t normalizationHistorySize = 64;
  static constexpr uint8_t normalizationTargetPercentile = 25;
  static constexpr float normalizationTargetAmplitude = 0.85f;
  uint8_t normalizationHistory_[normalizationHistorySize] = {};
  uint16_t normalizationHistogram_[normalizationHistogramBins] = {};
  uint16_t normalizationHistoryCount_ = 0;
  uint16_t normalizationHistoryIndex_ = 0;
  uint8_t normalizationDecimation_ = 0;
  uint32_t normalizationStartUs_ = 0;
  uint32_t normalizationLastUpdateUs_ = 0;
  float trackReference_ = normalizationStartupReference;
  bool normalizationLearning_ = false;
  bool normalizationHasReference_ = false;
  float lastBeatValue_ = 0.0f;
  uint32_t lastSampleUs_ = 0;
  uint32_t lastBeatMs_ = 0;
  float visualHeight_ = 0.0f;
  float targetVisualHeight_ = 0.0f;
  float normalizedAudio_ = 0.0f;
  float derivative_ = 0.0f;
  float lastDerivativeInput_ = 0.0f;
  bool derivativeHasSample_ = false;
  uint32_t derivativeLastSampleUs_ = 0;
  float channelWeights_[LedConfig::barCount] = {1, 1, 1, 1, 1};
  float targetChannelWeights_[LedConfig::barCount] = {1, 1, 1, 1, 1};
  float targetBarHeights_[LedConfig::barCount] = {};
  float renderedBarHeights_[LedConfig::barCount] = {};
  uint32_t pauseStartedMs_ = 0;
  float pauseHeights_[LedConfig::barCount] = {};
  uint32_t lastTransientUs_ = 0;
  uint32_t redistributionCount_ = 0;
  bool visualHasRenderTime_ = false;
  uint32_t lastRenderMs_ = 0;
  enum class PauseDisplay : uint8_t { Live, Retracting, Dark };
  PauseDisplay pauseDisplay_ = PauseDisplay::Live;
  bool lastTrackPlaying_ = false;
  uint8_t paletteIndex_ = 0;
  bool paletteInitialized_ = false;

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
  float diagnosticsVolumeEnvelopeSum_ = 0.0f;
  float diagnosticsNormalizedSum_ = 0.0f;
  float diagnosticsNormalizedMin_ = 0.0f;
  float diagnosticsNormalizedMax_ = 0.0f;
  float diagnosticsEnvelopeSum_ = 0.0f;
  float diagnosticsEnvelopeMin_ = 0.0f;
  float diagnosticsEnvelopeMax_ = 0.0f;
  uint32_t diagnosticsEnvelopeWindows_ = 0;
  uint32_t diagnosticsEnvelopeZeroWindows_ = 0;
  uint32_t diagnosticsNormalizedZeroWindows_ = 0;
  uint32_t diagnosticsMissingEnvelopeWindows_ = 0;
  uint32_t diagnosticsLastEnvelopeSequence_ = 0;
  bool diagnosticsHasEnvelopeSequence_ = false;
  bool envelopeTraceEnabled_ = false;
  bool envelopeTraceHeaderPending_ = false;
  uint32_t envelopeTraceRows_ = 0;
  uint32_t envelopeTraceDroppedRows_ = 0;
  A0BandAnalysis bandAnalysis_;
  bool bandAnalysisEnabled_ = false;
  bool bandTraceEnabled_ = false;
  bool bandTraceHeaderPending_ = false;
  uint32_t bandTraceRows_ = 0;
  uint32_t bandTraceDroppedRows_ = 0;
  static constexpr uint8_t bandNoiseCapacity = 16;
  uint16_t bandNoiseSamples_[A0BandAnalysis::bandCount][bandNoiseCapacity] = {};
  uint8_t bandNoiseSampleCount_ = 0;
  bool bandNoiseLocked_ = false;
  float bandNoiseFloor_[A0BandAnalysis::bandCount] = {};
  uint32_t bandWindowCount_ = 0;
  uint32_t bandValidWindows_ = 0;
  uint32_t bandRawGapCount_ = 0;
  uint64_t bandRawSum_[A0BandAnalysis::bandCount] = {};
  uint64_t bandCompensatedSum_[A0BandAnalysis::bandCount] = {};
  uint32_t bandValidCount_[A0BandAnalysis::bandCount] = {};
  uint32_t visualActiveFrames_ = 0;
  uint32_t visualExcludedFrames_ = 0;
  uint64_t visualHeightSum_ = 0;
  uint16_t visualHeightHistogram_[LedConfig::ledsPerBar + 1U] = {};
};
