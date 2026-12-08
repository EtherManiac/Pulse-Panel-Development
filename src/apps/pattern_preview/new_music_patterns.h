#pragma once

#include "patterns/pattern.h"

enum class NewMusicPatternId : uint8_t {
  DoubleHelix = 0,
  Gyroscope,
  WarpTunnel,
  BouncingOrb,
  RotatingPinwheel,
  TerrainFlyover,
  Eclipse,
  ElasticSpaceGrid,
  HyperspaceParallax,
  HourglassVortex,
  Breathing,
  ColorFlow,
  CometTrails,
  RadiatingSunrise,
  Scanner,
  Twinkle,
  FireEnergy,
  AudioEcho,
  BarWave,
  SplitHorizon,
  FallingBlocks,
  NegativeSpace,
  Orbit,
  AudioHistoryRibbon,
  InterferenceLattice,
  MosaicMorph,
  Count,
};

constexpr uint8_t newMusicPatternCount =
    static_cast<uint8_t>(NewMusicPatternId::Count);

const char* newMusicPatternName(NewMusicPatternId id);

// One reusable preview object owns the bounded state for the selected pattern.
// This keeps the preview firmware's RAM use close to the cost of its most
// stateful candidate instead of allocating state for all 16 at once.
class NewMusicPattern final : public Pattern {
 public:
  explicit NewMusicPattern(NewMusicPatternId id = NewMusicPatternId::Breathing);

  void setPattern(NewMusicPatternId id);
  NewMusicPatternId id() const;
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;

 private:
  static constexpr uint8_t particleCount = 24;
  static constexpr uint8_t historyCount = 60;

  void renderDoubleHelix(LedPanel& panel, uint32_t elapsedMs);
  void renderGyroscope(LedPanel& panel, uint32_t elapsedMs);
  void renderWarpTunnel(LedPanel& panel, uint32_t elapsedMs);
  void renderBouncingOrb(LedPanel& panel, uint32_t elapsedMs);
  void renderRotatingPinwheel(LedPanel& panel, uint32_t elapsedMs);
  void renderTerrainFlyover(LedPanel& panel, uint32_t elapsedMs);
  void renderEclipse(LedPanel& panel, uint32_t elapsedMs,
                    const VisualContext& context);
  void renderElasticSpaceGrid(LedPanel& panel, uint32_t elapsedMs);
  void renderHyperspaceParallax(LedPanel& panel, uint32_t elapsedMs);
  void renderHourglassVortex(LedPanel& panel, uint32_t elapsedMs);
  void renderBreathing(LedPanel& panel, uint32_t elapsedMs);
  void renderColorFlow(LedPanel& panel, uint32_t elapsedMs);
  void renderCometTrails(LedPanel& panel, uint32_t elapsedMs);
  void renderRadiatingSunrise(LedPanel& panel, uint32_t elapsedMs);
  void renderScanner(LedPanel& panel, uint32_t elapsedMs);
  void renderTwinkle(LedPanel& panel, uint32_t nowMs);
  void renderFireEnergy(LedPanel& panel, uint32_t nowMs);
  void renderAudioEcho(LedPanel& panel, uint32_t nowMs,
                       const VisualContext& context);
  void renderBarWave(LedPanel& panel, uint32_t elapsedMs);
  void renderSplitHorizon(LedPanel& panel, uint32_t elapsedMs,
                          const VisualContext& context);
  void renderFallingBlocks(LedPanel& panel, uint32_t nowMs);
  void renderNegativeSpace(LedPanel& panel, uint32_t elapsedMs);
  void renderOrbit(LedPanel& panel, uint32_t elapsedMs);
  void renderAudioHistoryRibbon(LedPanel& panel, uint32_t nowMs,
                                const VisualContext& context);
  void renderInterferenceLattice(LedPanel& panel, uint32_t elapsedMs);
  void renderMosaicMorph(LedPanel& panel, uint32_t elapsedMs);

  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  CRGB hueColor(uint8_t hue, uint8_t brightness) const;
  void drawSpatialPoint(LedPanel& panel, float x, float y,
                        const CRGB& color);
  void drawBarRange(LedPanel& panel, uint8_t bar, uint16_t first,
                    uint16_t last, const CRGB& color);
  void drawPerimeterPixel(LedPanel& panel, uint16_t index,
                          const CRGB& color);
  uint8_t historyValue(uint8_t delay) const;

  NewMusicPatternId id_;
  uint32_t startedMs_ = 0;
  uint32_t lastStepMs_ = 0;
  uint32_t randomState_ = 1;
  uint8_t paletteHue_ = 150;
  uint8_t direction_ = 0;
  uint8_t historyHead_ = 0;
  uint8_t state_[LedConfig::ledCount] = {};
  uint8_t history_[historyCount] = {};
  uint32_t particleBornMs_[particleCount] = {};
  uint16_t particlePosition_[particleCount] = {};
  uint8_t particleHue_[particleCount] = {};
  uint8_t particleActive_[particleCount] = {};
  uint32_t blockStartedMs_[LedConfig::barCount] = {};
  uint8_t blockSize_[LedConfig::barCount] = {};
  uint8_t blockHue_[LedConfig::barCount] = {};
};
