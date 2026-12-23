#pragma once

#include "patterns/pattern.h"

enum class NewMusicPatternId : uint8_t {
  DoubleHelix = 0,
  Gyroscope,
  WarpTunnel,
  BouncingOrb,
  RotatingPinwheel,
  OceanWave,
  ElasticSpaceGrid,
  Breathing,
  ColorFlow,
  CometTrails,
  RadiatingSunrise,
  Scanner,
  Twinkle,
  FireEnergy,
  BarWave,
  FallingBlocks,
  NegativeSpace,
  Orbit,
  InterferenceLattice,
  MosaicMorph,
  AuroraBorealis,
  LiquidChamber,
  BeatReactor,
  DualCurrents,
  IridescentLiquid,
  ChemicalReaction,
  ShiftingDunes,
  BioluminescentGrowth,
  CrystalGrowth,
  AtmosphericStorm,
  SpectralRefraction,
  // Append future manual-only selections here, before Count.
  Count,
};

constexpr uint8_t newMusicPatternCount =
    static_cast<uint8_t>(NewMusicPatternId::Count);

constexpr uint8_t firstUntestedPattern =
    static_cast<uint8_t>(NewMusicPatternId::SpectralRefraction) + 1;
constexpr uint8_t untestedPatternCount = newMusicPatternCount - firstUntestedPattern;
static_assert(untestedPatternCount <= 99, "Serial selections use at most two digits");
const char* newMusicPatternName(NewMusicPatternId id);

// One reusable preview object owns the bounded state for the selected pattern.
// This keeps the preview firmware's RAM use close to the cost of its most
// stateful candidate instead of allocating state for every catalogue entry at
// once.
class NewMusicPattern final : public Pattern {
 public:
  explicit NewMusicPattern(NewMusicPatternId id = NewMusicPatternId::Breathing);

  void setPattern(NewMusicPatternId id);
  NewMusicPatternId id() const;
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;

 private:
  static constexpr uint8_t particleCount = 24;

  void renderDoubleHelix(LedPanel& panel, uint32_t elapsedMs);
  void renderGyroscope(LedPanel& panel, uint32_t elapsedMs);
  void renderWarpTunnel(LedPanel& panel, uint32_t elapsedMs);
  void renderBouncingOrb(LedPanel& panel, uint32_t elapsedMs);
  void renderRotatingPinwheel(LedPanel& panel, uint32_t elapsedMs);
  void renderOceanWave(LedPanel& panel, uint32_t elapsedMs,
                       const VisualContext& context);
  void renderElasticSpaceGrid(LedPanel& panel, uint32_t elapsedMs);
  void renderBreathing(LedPanel& panel, uint32_t elapsedMs);
  void renderColorFlow(LedPanel& panel, uint32_t elapsedMs);
  void renderCometTrails(LedPanel& panel, uint32_t elapsedMs);
  void renderRadiatingSunrise(LedPanel& panel, uint32_t elapsedMs);
  void renderScanner(LedPanel& panel, uint32_t elapsedMs);
  void renderTwinkle(LedPanel& panel, uint32_t nowMs);
  void renderFireEnergy(LedPanel& panel, uint32_t nowMs,
                        const VisualContext& context);
  void renderBarWave(LedPanel& panel, uint32_t elapsedMs);
  void renderFallingBlocks(LedPanel& panel, uint32_t nowMs);
  void renderNegativeSpace(LedPanel& panel, uint32_t elapsedMs);
  void renderOrbit(LedPanel& panel, uint32_t elapsedMs);
  void renderInterferenceLattice(LedPanel& panel, uint32_t elapsedMs);
  void renderMosaicMorph(LedPanel& panel, uint32_t elapsedMs);

  // Local visual timing only. Never feeds back into the shared beat grid.
  struct BeatMotion {
    uint32_t hits[3] = {};
    uint32_t period = 500;
    uint8_t count = 0, color = 0;
    bool bassHigh = false, wideHigh = false;
    void advanceWholeBeat(uint32_t ms, const MusicAnalysis* music);
    void push(uint32_t ms);
    uint8_t hitBass[3] = {}, hitWide = 0;
    bool anchored = false;
    float flow = 0;
  } beat_;
  void chooseLiquidPalette();
  uint8_t liquidPalette_ = 0xFF;
  void renderPlaylistVisual(LedPanel& panel, const VisualContext& context,
                            uint32_t elapsedMs);

  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  CRGB hueColor(uint8_t hue, uint8_t brightness) const;
  void drawSpatialPoint(LedPanel& panel, float x, float y,
                        const CRGB& color);
  void drawBarRange(LedPanel& panel, uint8_t bar, uint16_t first,
                    uint16_t last, const CRGB& color);
  void drawPerimeterPixel(LedPanel& panel, uint16_t index,
                          const CRGB& color);

  NewMusicPatternId id_;
  uint32_t startedMs_ = 0;
  uint32_t lastStepMs_ = 0;
  uint32_t randomState_ = 1;
  uint8_t paletteHue_ = 150;
  uint8_t direction_ = 0;
  uint8_t state_[LedConfig::ledCount] = {};
  uint32_t particleBornMs_[particleCount] = {};
  uint16_t particlePosition_[particleCount] = {};
  uint8_t particleHue_[particleCount] = {};
  uint8_t particleActive_[particleCount] = {};
  uint32_t blockStartedMs_[LedConfig::barCount] = {};
  uint16_t blockPeriodMs_[LedConfig::barCount] = {};
  uint8_t blockSize_[LedConfig::barCount] = {};
  uint8_t blockHue_[LedConfig::barCount] = {};
  uint8_t blockBrightness_[LedConfig::barCount] = {};
  uint8_t fireBaseHeat_[LedConfig::barCount] = {};
  uint16_t negativeSpacePeriodMs_[LedConfig::barCount] = {};
  uint8_t elasticHue_[9] = {};
  uint16_t oceanPrimaryPeriodMs_ = 3200;
  uint16_t oceanSecondaryPeriodMs_ = 7000;
  uint8_t oceanWavelength_ = 32;
  int8_t oceanDirection_ = 1;
  int8_t oceanDiagonalSlope_ = 0;
};
