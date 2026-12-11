#pragma once

#include <FastLED.h>

#include "patterns/pattern.h"

// Events reserved for the Equalizer + Event and Playlist + Event apps.  This
// catalogue is deliberately separate from Event Mode's 20 manual events.
enum class OverlayEventPatternId : uint8_t {
  WhiteCurtainWipe = 0,
  BlackoutShock,
  ColorTakeover,
  ClosingShutter,
  ContrastInversion,
  WhiteScanBeam,
  CenterOutFlood,
  ColorSlam,
  BarLockdown,
  MonochromeFreeze,
  ImpactCross,
  SpotlightSweep,
  Guillotine,
  EnergyClamp,
  PowerSurge,
  Count,
};

constexpr uint8_t overlayEventPatternCount =
    static_cast<uint8_t>(OverlayEventPatternId::Count);

const char* overlayEventPatternName(OverlayEventPatternId id);

class OverlayEventPattern final {
 public:
  void begin(LedPanel& panel, const VisualContext& context);
  bool update(LedPanel& panel, const VisualContext& context);
  void trigger(LedPanel& panel, const VisualContext& context,
               OverlayEventPatternId id);
  void cancel();
  bool active() const;
  OverlayEventPatternId activeId() const;

 private:
  static constexpr uint8_t snapshotCount = 300;

  void render(LedPanel& panel, uint32_t elapsedMs);
  void renderCurtain(LedPanel& panel, float progress);
  void renderBlackout(LedPanel& panel, float progress);
  void renderTakeover(LedPanel& panel, float progress);
  void renderShutter(LedPanel& panel, float progress);
  void renderInversion(LedPanel& panel, float progress);
  void renderScanBeam(LedPanel& panel, float progress);
  void renderFlood(LedPanel& panel, float progress);
  void renderColorSlam(LedPanel& panel, float progress);
  void renderLockdown(LedPanel& panel, float progress);
  void renderFreeze(LedPanel& panel, float progress);
  void renderImpactCross(LedPanel& panel, float progress);
  void renderSpotlight(LedPanel& panel, float progress);
  void renderGuillotine(LedPanel& panel, float progress);
  void renderEnergyClamp(LedPanel& panel, float progress);
  void renderPowerSurge(LedPanel& panel, float progress);

  void paint(LedPanel& panel, uint8_t bar, uint16_t position,
             const CRGB& color, uint8_t opacity);
  void paintBaseGain(LedPanel& panel, uint8_t bar, uint16_t position,
                     uint8_t gain);
  float axis(uint8_t bar, uint16_t position) const;
  float xInches(uint8_t bar) const;
  float yInches(uint16_t position) const;
  CRGB eventColor(uint8_t index) const;
  CRGB snapshotColor(uint16_t index) const;
  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  uint16_t randomRange(uint16_t limit);
  float randomFloat(float minimum, float maximum);
  static float clamp01(float value);
  static uint8_t toByte(float value);

  OverlayEventPatternId id_ = OverlayEventPatternId::WhiteCurtainWipe;
  uint32_t startedMs_ = 0;
  uint32_t durationMs_ = 1000;
  uint32_t randomState_ = 1;
  uint8_t primaryColor_ = 0;
  uint8_t secondaryColor_ = 1;
  uint8_t direction_ = 0;
  uint8_t order_[5] = {2, 1, 3, 0, 4};
  float originX_ = 13.2f;
  float originY_ = 19.0f;
  float parameterA_ = 0.0f;
  float parameterB_ = 0.0f;
  bool active_ = false;
  uint8_t snapshot_[snapshotCount] = {};
};

// Weighted without-replacement-feeling selector shared by Apps 1 and 2.
// Recently selected events have weight 1; skipped events gain weight.
class OverlayEventPatternSelector {
 public:
  void reset();
  OverlayEventPatternId chooseNext();

 private:
  static constexpr uint8_t maximumWeight = 20;
  uint8_t weights_[overlayEventPatternCount] = {};
  OverlayEventPatternId previous_ = OverlayEventPatternId::Count;
};
