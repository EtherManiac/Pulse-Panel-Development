#pragma once

#include <FastLED.h>

#include "patterns/pattern.h"

// Events reserved for the Equalizer + Event and Playlist + Event apps. This
// catalogue is deliberately separate from Event Mode's standalone effects.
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
  bool trigger(LedPanel& panel, const VisualContext& context,
               OverlayEventPatternId id);
  void cancel();
  bool active() const;
  bool ready(uint32_t nowMs) const;
  OverlayEventPatternId activeId() const;

 private:
  // The snapshot covers all five bars (300 LEDs). This must not be uint8_t:
  // 300 would wrap to 44 and Monochrome Freeze would overwrite the next
  // members, including neighboring AppManager objects.
  static constexpr uint16_t snapshotCount = LedConfig::ledCount;

  void render(LedPanel& panel, uint32_t elapsedMs);
  void renderCurtain(LedPanel& panel, uint32_t elapsedMs);
  void renderBlackout(LedPanel& panel, uint32_t elapsedMs);
  void renderTakeover(LedPanel& panel, uint32_t elapsedMs);
  void renderShutter(LedPanel& panel, uint32_t elapsedMs);
  void renderInversion(LedPanel& panel, uint32_t elapsedMs);
  void renderScanBeam(LedPanel& panel, uint32_t elapsedMs);
  void renderFlood(LedPanel& panel, uint32_t elapsedMs);
  void renderColorSlam(LedPanel& panel, uint32_t elapsedMs);
  void renderLockdown(LedPanel& panel, uint32_t elapsedMs);
  void renderFreeze(LedPanel& panel, uint32_t elapsedMs);
  void renderImpactCross(LedPanel& panel, uint32_t elapsedMs);
  void renderSpotlight(LedPanel& panel, uint32_t elapsedMs);
  void renderGuillotine(LedPanel& panel, uint32_t elapsedMs);
  void renderEnergyClamp(LedPanel& panel, uint32_t elapsedMs);
  void renderPowerSurge(LedPanel& panel, uint32_t elapsedMs);

  void claim(LedPanel& panel, uint8_t bar, int16_t row, const CRGB& color);
  void claimRows(LedPanel& panel, int16_t first, int16_t last,
                 const CRGB& color);
  void claimBars(LedPanel& panel, uint8_t firstBar, uint8_t lastBar,
                 const CRGB& color);
  void claimAll(LedPanel& panel, const CRGB& color);
  void claimShutterRows(LedPanel& panel, int16_t first, int16_t last,
                        bool fromBottom);
  void claimDisk(LedPanel& panel, float centerX, float centerY,
                 float radius, const CRGB& color);
  void chooseColors();
  CRGB solidColor() const;
  CRGB highlightColor() const;
  CRGB scaleColor(const CRGB& color, uint8_t amount) const;
  CRGB blendColor(const CRGB& first, const CRGB& second,
                  uint8_t amount) const;
  CRGB diskColor(float normalizedRadius) const;
  CRGB scanTrailColor(int16_t lead, int16_t row) const;
  CRGB lockdownColor(uint8_t bar) const;
  CRGB powerTrailColor(uint8_t bar, int16_t head, int16_t row) const;
  CRGB powerHeadColor() const;
  CRGB inversionColor(const LedPanel& panel, uint8_t bar, uint16_t row) const;
  CRGB snapshotColor(uint16_t index) const;
  static float clamp01(float value);
  static uint8_t lerpByte(uint8_t first, uint8_t second, float amount);
  static uint16_t interpolateRow(uint16_t first, uint16_t second,
                                 uint32_t elapsed, uint32_t duration);

  static constexpr float barPitchIn = 4.25f;
  static constexpr float ledPitchIn = 38.0f / 59.0f;
  static constexpr float panelWidthIn = 17.0f;
  static constexpr float panelHeightIn = 38.0f;

  OverlayEventPatternId id_ = OverlayEventPatternId::WhiteCurtainWipe;
  uint32_t startedMs_ = 0;
  uint32_t cooldownUntilMs_ = 0;
  uint32_t durationMs_ = 1000;
  static constexpr uint32_t retriggerDeadTimeMs = 150;
  uint8_t snapshot_[snapshotCount] = {};
  CRGB colorA_ = CRGB(0, 80, 255);
  CRGB colorB_ = CRGB(0, 220, 255);
  CRGB colorC_ = CRGB(0, 255, 220);
  uint8_t colorMode_ = 0;
  bool active_ = false;
};

// Weighted selector shared by Apps 1 and 2. Recently selected events have
// weight 1; skipped events gain weight. A short cooldown prevents a visual
// short-loop from making the selector appear stuck on one effect.
class OverlayEventPatternSelector {
 public:
  void reset();
  OverlayEventPatternId chooseNext();

 private:
  static constexpr uint8_t maximumWeight = 20;
  static constexpr uint8_t recentHistoryCount = 4;
  uint8_t weights_[overlayEventPatternCount] = {};
  OverlayEventPatternId recent_[recentHistoryCount] = {};
  OverlayEventPatternId previous_ = OverlayEventPatternId::Count;
};
