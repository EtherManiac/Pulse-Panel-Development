#pragma once

#include "patterns/pattern.h"

enum class EventPatternId : uint8_t {
  Shockwave = 0,
  Supernova,
  Implosion,
  Fireworks,
  LightningStrike,
  PortalOpening,
  HyperspaceJump,
  ReactorOverload,
  LaserCrossfire,
  MatterTeleportation,
  Tsunami,
  GlassShatter,
  MeteorStorm,
  GravityReversal,
  VolcanicEruption,
  DominoCascade,
  DigitalGlitch,
  PrismBurst,
  Heartbeat,
  FinalCountdown,
  Count,
};

constexpr uint8_t eventPatternCount =
    static_cast<uint8_t>(EventPatternId::Count);

const char* eventPatternName(EventPatternId id);

// Event Mode's one-shot renderer. This catalogue is intentionally separate
// from the future overlay-event pool for Apps 1 and 2. It owns only fixed-size
// state for the selected event and never allocates a second LED frame buffer.
class EventPattern final : public Pattern {
 public:
  void begin(LedPanel& panel, const VisualContext& context) override;
  bool update(LedPanel& panel, const VisualContext& context) override;

  void selectNext();
  void selectPrevious();
  void select(EventPatternId id);
  EventPatternId selected() const;
  bool active() const;
  void trigger(LedPanel& panel, const VisualContext& context);
  void cancel(LedPanel& panel);

 private:
  static constexpr uint8_t particleCount = 24;
  static constexpr uint8_t segmentCount = 8;

  struct Particle {
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    uint8_t hue = 0;
    uint8_t brightness = 180;
    bool active = false;
  };

  struct Segment {
    float x1 = 0.0f;
    float y1 = 0.0f;
    float x2 = 0.0f;
    float y2 = 0.0f;
    uint8_t hue = 0;
    uint8_t brightness = 180;
  };

  void renderShockwave(LedPanel& panel, uint32_t elapsedMs);
  void renderSupernova(LedPanel& panel, uint32_t elapsedMs);
  void renderImplosion(LedPanel& panel, uint32_t elapsedMs);
  void renderFireworks(LedPanel& panel, uint32_t elapsedMs);
  void renderLightning(LedPanel& panel, uint32_t elapsedMs);
  void renderPortal(LedPanel& panel, uint32_t elapsedMs);
  void renderHyperspace(LedPanel& panel, uint32_t elapsedMs);
  void renderReactor(LedPanel& panel, uint32_t elapsedMs);
  void renderLaser(LedPanel& panel, uint32_t elapsedMs);
  void renderMatter(LedPanel& panel, uint32_t elapsedMs);
  void renderTsunami(LedPanel& panel, uint32_t elapsedMs);
  void renderGlass(LedPanel& panel, uint32_t elapsedMs);
  void renderMeteors(LedPanel& panel, uint32_t elapsedMs);
  void renderGravity(LedPanel& panel, uint32_t elapsedMs);
  void renderVolcano(LedPanel& panel, uint32_t elapsedMs);
  void renderDomino(LedPanel& panel, uint32_t elapsedMs);
  void renderGlitch(LedPanel& panel, uint32_t elapsedMs);
  void renderPrism(LedPanel& panel, uint32_t elapsedMs);
  void renderHeartbeat(LedPanel& panel, uint32_t elapsedMs);
  void renderCountdown(LedPanel& panel, uint32_t elapsedMs);

  void resetParticles();
  void drawPoint(LedPanel& panel, float x, float y, const CRGB& color,
                 uint8_t radius = 0);
  void drawLine(LedPanel& panel, float x1, float y1, float x2, float y2,
                const CRGB& color);
  void drawRing(LedPanel& panel, float x, float y, float radius,
                float width, const CRGB& color);
  void drawGlow(LedPanel& panel, float x, float y, float radius,
                const CRGB& color);
  void drawBarFill(LedPanel& panel, uint8_t bar, uint16_t height,
                   const CRGB& color);
  CRGB color(uint8_t hue, uint8_t brightness) const;
  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  float randomFloat(float minimum, float maximum);

  EventPatternId selected_ = EventPatternId::Shockwave;
  EventPatternId activeId_ = EventPatternId::Shockwave;
  uint32_t startedMs_ = 0;
  uint32_t durationMs_ = 1000;
  uint32_t randomState_ = 1;
  uint8_t paletteHue_ = 150;
  uint8_t direction_ = 0;
  float originX_ = 0.0f;
  float originY_ = 29.5f;
  float parameterA_ = 0.0f;
  float parameterB_ = 0.0f;
  bool active_ = false;
  Particle particles_[particleCount];
  Segment segments_[segmentCount];

  bool updateFrame(LedPanel& panel, const VisualContext& context,
                   bool clearFrame);
};

// Shared event catalogue selection policy. Each owning app gets its own
// history, while all apps draw from the same EventPatternId/name pool.
class EventPatternSelector {
 public:
  void reset();
  EventPatternId chooseNext();

 private:
  static constexpr uint8_t maximumWeight = 20;
  uint8_t weights_[eventPatternCount] = {};
  EventPatternId previous_ = EventPatternId::Count;
};
