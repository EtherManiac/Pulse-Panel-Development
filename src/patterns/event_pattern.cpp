#include "patterns/event_pattern.h"

#include <FastLED.h>
#include <math.h>

#include "config/led_config.h"

namespace {
constexpr float pi = 3.14159265f;
constexpr float twoPi = 6.28318531f;
constexpr float panelCenterY = 29.5f;
constexpr float barSpacing = 6.6f;
constexpr uint8_t maxEventParticles = 24;

const char* const names[eventPatternCount] = {
    "01 Shockwave",          "02 Supernova",          "03 Implosion",
    "04 Fireworks",          "05 Lightning Strike",   "06 Portal Opening",
    "07 Hyperspace Jump",    "08 Reactor Overload",   "09 Laser Crossfire",
    "10 Matter Teleportation", "11 Tsunami",          "12 Glass Shatter",
    "13 Meteor Storm",       "14 Gravity Reversal",   "15 Volcanic Eruption",
    "16 Domino Cascade",     "17 Digital Glitch",     "18 Prism Burst",
    "19 Heartbeat",          "20 The Final Countdown",
};

float clamp01(float value) {
  return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

uint8_t fadeBrightness(uint8_t brightness, float amount) {
  return static_cast<uint8_t>(brightness * clamp01(amount));
}
}  // namespace

const char* eventPatternName(EventPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  return index < eventPatternCount ? names[index] : "Unknown event";
}

void EventPattern::begin(LedPanel& panel, const VisualContext&) {
  active_ = false;
  resetParticles();
  panel.clear();
}

bool EventPattern::update(LedPanel& panel, const VisualContext& context) {
  return updateFrame(panel, context, true);
}

bool EventPattern::updateOverlay(LedPanel& panel,
                                 const VisualContext& context) {
  return updateFrame(panel, context, false);
}

bool EventPattern::updateFrame(LedPanel& panel, const VisualContext& context,
                               bool clearFrame) {
  if (clearFrame) panel.clear();
  if (!active_) return false;

  const uint32_t elapsedMs = context.nowMs - startedMs_;
  if (elapsedMs >= durationMs_) {
    active_ = false;
    if (clearFrame) panel.clear();
    return true;
  }

  switch (activeId_) {
    case EventPatternId::Shockwave: renderShockwave(panel, elapsedMs); break;
    case EventPatternId::Supernova: renderSupernova(panel, elapsedMs); break;
    case EventPatternId::Implosion: renderImplosion(panel, elapsedMs); break;
    case EventPatternId::Fireworks: renderFireworks(panel, elapsedMs); break;
    case EventPatternId::LightningStrike: renderLightning(panel, elapsedMs); break;
    case EventPatternId::PortalOpening: renderPortal(panel, elapsedMs); break;
    case EventPatternId::HyperspaceJump: renderHyperspace(panel, elapsedMs); break;
    case EventPatternId::ReactorOverload: renderReactor(panel, elapsedMs); break;
    case EventPatternId::LaserCrossfire: renderLaser(panel, elapsedMs); break;
    case EventPatternId::MatterTeleportation: renderMatter(panel, elapsedMs); break;
    case EventPatternId::Tsunami: renderTsunami(panel, elapsedMs); break;
    case EventPatternId::GlassShatter: renderGlass(panel, elapsedMs); break;
    case EventPatternId::MeteorStorm: renderMeteors(panel, elapsedMs); break;
    case EventPatternId::GravityReversal: renderGravity(panel, elapsedMs); break;
    case EventPatternId::VolcanicEruption: renderVolcano(panel, elapsedMs); break;
    case EventPatternId::DominoCascade: renderDomino(panel, elapsedMs); break;
    case EventPatternId::DigitalGlitch: renderGlitch(panel, elapsedMs); break;
    case EventPatternId::PrismBurst: renderPrism(panel, elapsedMs); break;
    case EventPatternId::Heartbeat: renderHeartbeat(panel, elapsedMs); break;
    case EventPatternId::FinalCountdown: renderCountdown(panel, elapsedMs); break;
    case EventPatternId::Count: break;
  }
  return false;
}

void EventPattern::selectNext() {
  selected_ = static_cast<EventPatternId>(
      (static_cast<uint8_t>(selected_) + 1U) % eventPatternCount);
}

void EventPattern::selectPrevious() {
  selected_ = static_cast<EventPatternId>(
      (static_cast<uint8_t>(selected_) + eventPatternCount - 1U) %
      eventPatternCount);
}

void EventPattern::select(EventPatternId id) {
  const uint8_t index = static_cast<uint8_t>(id);
  selected_ = static_cast<EventPatternId>(index % eventPatternCount);
}

EventPatternId EventPattern::selected() const { return selected_; }
bool EventPattern::active() const { return active_; }

void EventPattern::trigger(LedPanel& panel, const VisualContext& context) {
  activeId_ = selected_;
  startedMs_ = context.nowMs;
  randomState_ = (0xC001D00DU + static_cast<uint8_t>(activeId_) * 7919U) ^
                 (context.nowMs * 2654435761UL);
  paletteHue_ = static_cast<uint8_t>(nextRandom() & 0xFFU);
  direction_ = randomByte(2);
  originX_ = randomFloat(-3.5f, 3.5f);
  originY_ = randomFloat(23.0f, 37.0f);
  parameterA_ = 0.0f;
  parameterB_ = 0.0f;
  durationMs_ = 1200;
  resetParticles();

  switch (activeId_) {
    case EventPatternId::Shockwave:
      durationMs_ = static_cast<uint32_t>(randomFloat(700, 1500));
      parameterA_ = randomFloat(1.0f, 3.0f);
      break;
    case EventPatternId::Supernova:
      durationMs_ = static_cast<uint32_t>(randomFloat(2000, 4000));
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        const float angle = randomFloat(0, twoPi);
        const float speed = randomFloat(8.0f, 22.0f);
        particles_[i].x = originX_;
        particles_[i].y = originY_;
        particles_[i].vx = cosf(angle) * speed;
        particles_[i].vy = sinf(angle) * speed;
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(70));
        particles_[i].brightness = 160 + randomByte(90);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::Implosion:
      durationMs_ = static_cast<uint32_t>(randomFloat(1000, 2000));
      parameterA_ = randomFloat(22.0f, 32.0f);
      break;
    case EventPatternId::Fireworks:
      durationMs_ = static_cast<uint32_t>(randomFloat(2500, 5000));
      originX_ = randomFloat(-4.0f, 4.0f);
      originY_ = randomFloat(34.0f, 48.0f);
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        const float angle = randomFloat(-2.9f, -0.25f);
        const float speed = randomFloat(7.0f, 17.0f);
        particles_[i].x = originX_;
        particles_[i].y = originY_;
        particles_[i].vx = cosf(angle) * speed;
        particles_[i].vy = sinf(angle) * speed;
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(80));
        particles_[i].brightness = 150 + randomByte(100);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::LightningStrike: {
      durationMs_ = static_cast<uint32_t>(randomFloat(400, 1000));
      float x = randomFloat(-10.0f, 10.0f);
      for (uint8_t i = 0; i < segmentCount; ++i) {
        segments_[i].x1 = x;
        segments_[i].y1 = 59.0f - i * 7.0f;
        x += randomFloat(-4.2f, 4.2f);
        segments_[i].x2 = x;
        segments_[i].y2 = segments_[i].y1 - randomFloat(5.0f, 9.0f);
        segments_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(24));
        segments_[i].brightness = 160 + randomByte(90);
      }
      break;
    }
    case EventPatternId::PortalOpening:
      durationMs_ = static_cast<uint32_t>(randomFloat(2000, 4000));
      originY_ = randomFloat(24.0f, 36.0f);
      parameterA_ = randomFloat(8.0f, 14.0f);
      parameterB_ = randomFloat(15.0f, 25.0f);
      break;
    case EventPatternId::HyperspaceJump:
      durationMs_ = static_cast<uint32_t>(randomFloat(1500, 3000));
      originX_ = randomFloat(-2.0f, 2.0f);
      originY_ = randomFloat(23.0f, 36.0f);
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        particles_[i].x = randomFloat(-13.0f, 13.0f);
        particles_[i].y = randomFloat(4.0f, 56.0f);
        particles_[i].vx = 0.0f;
        particles_[i].vy = 0.0f;
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(35));
        particles_[i].brightness = 140 + randomByte(110);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::ReactorOverload:
      durationMs_ = static_cast<uint32_t>(randomFloat(2500, 4500));
      parameterA_ = randomFloat(2.0f, 5.0f);
      break;
    case EventPatternId::LaserCrossfire:
      durationMs_ = static_cast<uint32_t>(randomFloat(800, 2000));
      parameterA_ = randomFloat(20.0f, 33.0f);
      break;
    case EventPatternId::MatterTeleportation:
      durationMs_ = static_cast<uint32_t>(randomFloat(2000, 4000));
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        const float angle = randomFloat(0, twoPi);
        const float radius = randomFloat(2.0f, 9.0f);
        particles_[i].x = cosf(angle) * radius;
        particles_[i].y = originY_ + sinf(angle) * radius;
        particles_[i].vx = randomFloat(-4.0f, 4.0f);
        particles_[i].vy = randomFloat(-3.0f, 5.0f);
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(55));
        particles_[i].brightness = 120 + randomByte(120);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::Tsunami:
      durationMs_ = static_cast<uint32_t>(randomFloat(2000, 4000));
      parameterA_ = randomFloat(8.0f, 15.0f);
      parameterB_ = randomFloat(0.0f, 1.0f);
      break;
    case EventPatternId::GlassShatter:
      durationMs_ = static_cast<uint32_t>(randomFloat(1500, 3000));
      originY_ = randomFloat(20.0f, 42.0f);
      for (uint8_t i = 0; i < segmentCount; ++i) {
        const float angle = randomFloat(0, twoPi);
        const float length = randomFloat(7.0f, 22.0f);
        segments_[i] = {originX_, originY_, originX_ + cosf(angle) * length,
                        originY_ + sinf(angle) * length,
                        static_cast<uint8_t>(paletteHue_ + randomByte(35)),
                        static_cast<uint8_t>(130 + randomByte(110))};
      }
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        particles_[i].x = originX_;
        particles_[i].y = originY_;
        particles_[i].vx = randomFloat(-18.0f, 18.0f);
        particles_[i].vy = randomFloat(-8.0f, 18.0f);
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(45));
        particles_[i].brightness = 130 + randomByte(110);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::MeteorStorm:
      durationMs_ = static_cast<uint32_t>(randomFloat(2000, 4000));
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        particles_[i].x = randomFloat(-16.0f, 16.0f);
        particles_[i].y = randomFloat(35.0f, 70.0f) + i * 1.2f;
        particles_[i].vx = randomFloat(-5.0f, 5.0f);
        particles_[i].vy = randomFloat(-15.0f, -8.0f);
        particles_[i].hue = static_cast<uint8_t>(20 + randomByte(35));
        particles_[i].brightness = 140 + randomByte(110);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::GravityReversal:
      durationMs_ = static_cast<uint32_t>(randomFloat(2500, 4500));
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        particles_[i].x = randomFloat(-13.0f, 13.0f);
        particles_[i].y = randomFloat(0.0f, 7.0f);
        particles_[i].vx = randomFloat(-1.5f, 1.5f);
        particles_[i].vy = randomFloat(13.0f, 23.0f);
        particles_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(90));
        particles_[i].brightness = 130 + randomByte(110);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::VolcanicEruption:
      durationMs_ = static_cast<uint32_t>(randomFloat(3000, 5000));
      for (uint8_t i = 0; i < maxEventParticles; ++i) {
        particles_[i].x = randomFloat(-5.5f, 5.5f);
        particles_[i].y = 3.0f;
        particles_[i].vx = randomFloat(-6.0f, 6.0f);
        particles_[i].vy = randomFloat(10.0f, 23.0f);
        particles_[i].hue = static_cast<uint8_t>(randomByte(36));
        particles_[i].brightness = 120 + randomByte(120);
        particles_[i].active = true;
      }
      break;
    case EventPatternId::DominoCascade:
      durationMs_ = static_cast<uint32_t>(randomFloat(1000, 2500));
      direction_ = randomByte(2);
      break;
    case EventPatternId::DigitalGlitch:
      durationMs_ = static_cast<uint32_t>(randomFloat(600, 1500));
      for (uint8_t i = 0; i < segmentCount; ++i) {
        segments_[i].x1 = randomFloat(-13.0f, 13.0f);
        segments_[i].y1 = randomFloat(4.0f, 54.0f);
        segments_[i].x2 = randomFloat(-5.0f, 5.0f);
        segments_[i].y2 = randomFloat(2.0f, 10.0f);
        segments_[i].hue = static_cast<uint8_t>(paletteHue_ + randomByte(110));
        segments_[i].brightness = 90 + randomByte(130);
      }
      break;
    case EventPatternId::PrismBurst:
      durationMs_ = static_cast<uint32_t>(randomFloat(1500, 3000));
      direction_ = randomByte(2);
      break;
    case EventPatternId::Heartbeat:
      durationMs_ = static_cast<uint32_t>(randomFloat(800, 1800));
      parameterA_ = randomFloat(150.0f, 300.0f);
      break;
    case EventPatternId::FinalCountdown:
      durationMs_ = static_cast<uint32_t>(randomFloat(3000, 5000));
      direction_ = randomByte(2);
      break;
    case EventPatternId::Count: break;
  }

  active_ = true;
}

void EventPattern::cancel(LedPanel& panel) {
  (void)panel;
  active_ = false;
  resetParticles();
}

void EventPattern::resetParticles() {
  for (uint8_t i = 0; i < particleCount; ++i) particles_[i] = Particle{};
  for (uint8_t i = 0; i < segmentCount; ++i) segments_[i] = Segment{};
}

void EventPattern::renderShockwave(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float radius = progress * 34.0f;
  drawRing(panel, originX_, originY_, radius, parameterA_,
           color(paletteHue_, fadeBrightness(235, 1.0f - progress * 0.78f)));
}

void EventPattern::renderSupernova(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float core = progress < 0.25f ? progress / 0.25f
                                     : 1.0f - clamp01((progress - 0.25f) / 0.75f);
  drawGlow(panel, originX_, originY_, 2.5f + core * 4.0f,
           color(paletteHue_ + 35, fadeBrightness(255, core)));
  const float age = progress * durationMs_ / 1000.0f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    drawPoint(panel, p.x + p.vx * age, p.y + p.vy * age - age * age * 3.0f,
              color(p.hue, fadeBrightness(p.brightness, 1.0f - progress)));
  }
}

void EventPattern::renderImplosion(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float radius = parameterA_ * (1.0f - progress);
  drawRing(panel, originX_, originY_, radius, 1.5f,
           color(paletteHue_ + 75, fadeBrightness(230, 1.0f - progress * 0.5f)));
  drawGlow(panel, originX_, originY_, 2.0f + progress * 5.0f,
           color(paletteHue_ + 25, fadeBrightness(255, progress)));
}

void EventPattern::renderFireworks(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float launch = clamp01(progress / 0.30f);
  if (progress < 0.38f) {
    const float y = launch * originY_;
    drawLine(panel, originX_, max(0.0f, y - 7.0f), originX_, y,
             color(paletteHue_ + 35, 230));
    drawGlow(panel, originX_, y, 2.5f, color(paletteHue_ + 35, 255));
    return;
  }
  const float age = (progress - 0.38f) * durationMs_ / 1000.0f;
  const float fade = 1.0f - clamp01(age / 3.0f);
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float x = p.x + p.vx * age;
    const float y = p.y + p.vy * age - age * age * 4.6f;
    drawPoint(panel, x, y, color(p.hue, fadeBrightness(p.brightness, fade)));
  }
}

void EventPattern::renderLightning(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float flash = progress < 0.18f ? 1.0f : 1.0f - clamp01((progress - 0.18f) / 0.82f);
  for (uint8_t i = 0; i < segmentCount; ++i) {
    drawLine(panel, segments_[i].x1, segments_[i].y1, segments_[i].x2,
             segments_[i].y2, color(segments_[i].hue, fadeBrightness(255, flash)));
  }
}

void EventPattern::renderPortal(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float open = progress < 0.35f ? progress / 0.35f
                                     : progress < 0.72f
                                           ? 1.0f
                                           : 1.0f - (progress - 0.72f) / 0.28f;
  const float pulse = 0.82f + sinf(elapsedMs * 0.009f) * 0.18f;
  for (uint8_t ring = 0; ring < 3; ++ring) {
    drawRing(panel, originX_, originY_, parameterA_ * open + ring * 1.5f,
             1.0f, color(paletteHue_ + ring * 35U,
                         fadeBrightness(220, open * pulse)));
  }
  drawGlow(panel, originX_, originY_, parameterB_ * 0.45f * open,
           color(paletteHue_ + 90, fadeBrightness(100, open)));
}

void EventPattern::renderHyperspace(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float travel = progress * 1.15f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float depth = 1.0f - fmodf((i * 0.037f + travel), 1.0f);
    const float scale = 0.35f + (1.0f - depth) * 2.7f;
    const float x = originX_ + (p.x - originX_) * scale;
    const float y = originY_ + (p.y - originY_) * scale;
    drawLine(panel, originX_ + (p.x - originX_) * scale * 0.72f,
             originY_ + (p.y - originY_) * scale * 0.72f, x, y,
             color(p.hue, fadeBrightness(p.brightness, 0.45f + scale * 0.18f)));
  }
}

void EventPattern::renderReactor(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float charge = progress < 0.72f ? progress / 0.72f
                                       : 1.0f - clamp01((progress - 0.72f) / 0.28f);
  const uint8_t hue = charge < 0.65f ? paletteHue_ + 145 : paletteHue_ + 25;
  drawGlow(panel, originX_, panelCenterY, 2.0f + charge * parameterA_,
           color(hue, fadeBrightness(255, charge)));
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float distance = fabsf(static_cast<int8_t>(bar) - 2.0f);
    const uint16_t height = static_cast<uint16_t>(
        constrain(4.0f + charge * (26.0f - distance * 4.0f), 0.0f, 59.0f));
    drawBarFill(panel, bar, height,
                color(hue + static_cast<uint8_t>(distance * 12.0f),
                      fadeBrightness(150, charge)));
  }
  if (progress > 0.72f) {
    drawRing(panel, originX_, panelCenterY, (progress - 0.72f) * 80.0f,
             2.0f, color(paletteHue_ + 25, fadeBrightness(230, 1.0f - progress)));
  }
}

void EventPattern::renderLaser(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float meet = progress < 0.62f ? progress / 0.62f : 1.0f;
  const float leftY = 5.0f + parameterA_ * (1.0f - meet);
  const float rightY = 54.0f - parameterA_ * (1.0f - meet);
  drawLine(panel, -16.0f, leftY, 16.0f, rightY,
           color(paletteHue_, fadeBrightness(230, 1.0f - progress * 0.45f)));
  drawLine(panel, 16.0f, leftY, -16.0f, rightY,
           color(paletteHue_ + 105, fadeBrightness(230, 1.0f - progress * 0.45f)));
  if (progress > 0.52f) {
    const float spark = 1.0f - clamp01((progress - 0.52f) / 0.48f);
    drawGlow(panel, 0.0f, panelCenterY, 3.0f + spark * 5.0f,
             color(paletteHue_ + 45, fadeBrightness(255, spark)));
  }
}

void EventPattern::renderMatter(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float scatter = progress < 0.25f ? progress / 0.25f
                                         : progress < 0.72f
                                               ? 1.0f
                                               : 1.0f - (progress - 0.72f) / 0.28f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float x = originX_ + p.x * scatter + p.vx * scatter * progress;
    const float y = originY_ + (p.y - originY_) * scatter +
                    p.vy * scatter * progress;
    drawPoint(panel, x, y, color(p.hue, fadeBrightness(p.brightness, 1.0f - progress * 0.35f)));
  }
  drawGlow(panel, originX_, originY_, 2.0f + (1.0f - scatter) * 7.0f,
           color(paletteHue_ + 70, fadeBrightness(180, 1.0f - progress * 0.4f)));
}

void EventPattern::renderTsunami(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float crest = -16.0f + progress * 32.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float x = (static_cast<int8_t>(bar) - 2) * barSpacing;
    const float distance = (x - crest) * (direction_ == 0 ? 1.0f : -1.0f);
    float profile = 0.0f;
    if (distance < 0.0f && distance > -parameterA_ * 2.4f) {
      const float t = (distance + parameterA_ * 2.4f) / (parameterA_ * 2.4f);
      profile = t * t * (3.0f - 2.0f * t);
    } else if (distance >= 0.0f && distance < parameterA_) {
      profile = 1.0f - sqrtf(distance / parameterA_);
    }
    const uint16_t height = static_cast<uint16_t>(
        constrain(7.0f + profile * (parameterA_ + 8.0f), 2.0f, 57.0f));
    drawBarFill(panel, bar, height, color(150 + static_cast<uint8_t>(profile * 35),
                                          75 + static_cast<uint8_t>(profile * 100)));
    if (profile > 0.45f) {
      drawBarFill(panel, bar, static_cast<uint16_t>(height + 1),
                  color(175, 160 + static_cast<uint8_t>(profile * 80)));
    }
  }
}

void EventPattern::renderGlass(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float spread = 1.0f + progress * 1.5f;
  const float fade = 1.0f - progress;
  for (uint8_t i = 0; i < segmentCount; ++i) {
    drawLine(panel, segments_[i].x1, segments_[i].y1,
             originX_ + (segments_[i].x2 - originX_) * spread,
             originY_ + (segments_[i].y2 - originY_) * spread,
             color(segments_[i].hue, fadeBrightness(segments_[i].brightness, fade)));
  }
  const float age = elapsedMs / 1000.0f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    drawPoint(panel, p.x + p.vx * age, p.y + p.vy * age - age * age * 6.0f,
              color(p.hue, fadeBrightness(p.brightness, fade)));
  }
}

void EventPattern::renderMeteors(LedPanel& panel, uint32_t elapsedMs) {
  const float age = elapsedMs / 1000.0f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float x = p.x + p.vx * age;
    const float y = p.y + p.vy * age;
    for (uint8_t tail = 0; tail < 5; ++tail) {
      drawPoint(panel, x - p.vx * tail * 0.08f, y - p.vy * tail * 0.08f,
                color(p.hue, static_cast<uint8_t>(p.brightness - tail * 25U)));
    }
  }
}

void EventPattern::renderGravity(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float age = elapsedMs / 1000.0f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float local = progress < 0.52f ? age : (durationMs_ / 1000.0f - age);
    const float y = p.y + p.vy * max(0.0f, local) -
                    7.0f * max(0.0f, local) * max(0.0f, local);
    drawPoint(panel, p.x + p.vx * age, y,
              color(p.hue, fadeBrightness(p.brightness, 1.0f - progress * 0.55f)));
  }
}

void EventPattern::renderVolcano(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float eruption = progress < 0.25f ? progress / 0.25f
                                          : 1.0f - clamp01((progress - 0.25f) / 0.75f);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float distance = fabsf(static_cast<int8_t>(bar) - 2.0f);
    const uint16_t base = static_cast<uint16_t>(4.0f + eruption * (8.0f - distance));
    drawBarFill(panel, bar, base, color(230, 90 + static_cast<uint8_t>(eruption * 100)));
  }
  const float age = elapsedMs / 1000.0f;
  for (uint8_t i = 0; i < maxEventParticles; ++i) {
    const Particle& p = particles_[i];
    const float x = p.x + p.vx * age;
    const float y = p.y + p.vy * age - age * age * 6.0f;
    drawPoint(panel, x, y, color(p.hue, fadeBrightness(p.brightness, eruption + 0.15f)));
  }
  drawGlow(panel, 0.0f, 3.0f, 4.0f + eruption * 3.0f,
           color(155, fadeBrightness(255, eruption)));
}

void EventPattern::renderDomino(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t order = direction_ == 0 ? bar : 4 - bar;
    const float local = progress * 1.45f - order * 0.18f;
    const float envelope = clamp01(local < 0.0f ? 0.0f : sinf(local * pi));
    const uint16_t height = static_cast<uint16_t>(envelope * 56.0f);
    drawBarFill(panel, bar, height,
                color(paletteHue_ + order * 16U,
                      static_cast<uint8_t>(50 + envelope * 190.0f)));
  }
}

void EventPattern::renderGlitch(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float strength = sinf(progress * pi);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const uint8_t block = static_cast<uint8_t>((row / 6U + bar) % segmentCount);
      const int16_t shifted = static_cast<int16_t>(row) +
                              static_cast<int16_t>(segments_[block].y2 * strength);
      if (shifted < 0 || shifted >= static_cast<int16_t>(LedConfig::ledsPerBar)) continue;
      const uint8_t brightness = static_cast<uint8_t>(55 + strength * 145.0f);
      panel.setBarPixel(bar, static_cast<uint16_t>(shifted),
                        color(segments_[block].hue + bar * 12U, brightness));
    }
  }
}

void EventPattern::renderPrism(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float fan = progress < 0.62f ? progress / 0.62f : 1.0f;
  const float fade = progress > 0.72f ? 1.0f - (progress - 0.72f) / 0.28f : 1.0f;
  const float entryX = direction_ == 0 ? -16.0f : 16.0f;
  const float entryY = direction_ == 0 ? panelCenterY : 2.0f;
  for (uint8_t beam = 0; beam < 6; ++beam) {
    const float targetX = direction_ == 0 ? 13.0f - beam * 5.2f : -13.0f + beam * 5.2f;
    const float targetY = 10.0f + beam * 9.0f;
    drawLine(panel, entryX, entryY, targetX * fan, targetY * fan +
             panelCenterY * (1.0f - fan),
             color(static_cast<uint8_t>(beam * 35U), fadeBrightness(220, fade)));
  }
}

void EventPattern::renderHeartbeat(LedPanel& panel, uint32_t elapsedMs) {
  const uint32_t first = static_cast<uint32_t>(parameterA_);
  const uint32_t cycle = first + 700U;
  const uint32_t local = elapsedMs % cycle;
  float pulse = 0.0f;
  if (local < first) {
    const uint32_t beat = local < first / 2U ? local : local - first / 2U;
    const uint32_t beatLength = first / 2U;
    pulse = 1.0f - static_cast<float>(beat) / beatLength;
  }
  drawRing(panel, originX_, originY_, 2.0f + pulse * 23.0f, 2.0f,
           color(paletteHue_ + 235, fadeBrightness(225, pulse)));
  drawGlow(panel, originX_, originY_, 2.5f + pulse * 3.0f,
           color(paletteHue_ + 235, fadeBrightness(255, pulse)));
}

void EventPattern::renderCountdown(LedPanel& panel, uint32_t elapsedMs) {
  const float progress = elapsedMs / static_cast<float>(durationMs_);
  const float buildup = progress < 0.78f ? progress / 0.78f : 1.0f;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const uint8_t order = direction_ == 0 ? bar : 4 - bar;
    const float joined = clamp01(buildup * 1.5f - order * 0.23f);
    const uint16_t height = static_cast<uint16_t>(joined * 58.0f);
    const uint8_t hue = joined < 0.5f ? 0 : static_cast<uint8_t>(joined * 70.0f);
    drawBarFill(panel, bar, height, color(hue, 75 + static_cast<uint8_t>(joined * 160.0f)));
  }
  if (progress >= 0.78f) {
    const float release = (progress - 0.78f) / 0.22f;
    drawRing(panel, 0.0f, panelCenterY, release * 34.0f, 2.0f,
             color(95, fadeBrightness(235, 1.0f - release)));
  }
}

void EventPattern::drawPoint(LedPanel& panel, float x, float y,
                             const CRGB& source, uint8_t radius) {
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = (static_cast<int8_t>(bar) - 2) * barSpacing;
    const float horizontal = fabsf(x - barX);
    if (horizontal > 8.0f + radius) continue;
    const uint8_t horizontalWeight = static_cast<uint8_t>(constrain(
        255.0f - horizontal * 30.0f, 20.0f, 255.0f));
    const int16_t center = static_cast<int16_t>(lroundf(y));
    for (int8_t offset = -static_cast<int8_t>(radius + 1);
         offset <= static_cast<int8_t>(radius + 1); ++offset) {
      const int16_t row = center + offset;
      if (row < 0 || row >= static_cast<int16_t>(LedConfig::ledsPerBar)) continue;
      const uint8_t vertical = static_cast<uint8_t>(
          constrain(255.0f - fabsf(static_cast<float>(offset)) * 95.0f,
                    20.0f, 255.0f));
      CRGB weighted = source;
      weighted.nscale8_video(static_cast<uint8_t>(
          (static_cast<uint16_t>(horizontalWeight) * vertical) / 255U));
      panel.blendBarPixelByMaximum(bar, static_cast<uint16_t>(row), weighted);
    }
  }
}

void EventPattern::drawLine(LedPanel& panel, float x1, float y1, float x2,
                            float y2, const CRGB& source) {
  for (uint8_t step = 0; step <= 32; ++step) {
    const float t = step / 32.0f;
    drawPoint(panel, x1 + (x2 - x1) * t, y1 + (y2 - y1) * t, source);
  }
}

void EventPattern::drawRing(LedPanel& panel, float x, float y, float radius,
                            float width, const CRGB& source) {
  if (radius <= 0.1f) {
    drawPoint(panel, x, y, source, 1);
    return;
  }
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = (static_cast<int8_t>(bar) - 2) * barSpacing;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float distance = sqrtf((barX - x) * (barX - x) +
                                   (static_cast<float>(row) - y) *
                                       (static_cast<float>(row) - y));
      const float difference = fabsf(distance - radius);
      if (difference > width) continue;
      CRGB weighted = source;
      weighted.nscale8_video(static_cast<uint8_t>(
          constrain(255.0f - difference * 120.0f, 20.0f, 255.0f)));
      panel.blendBarPixelByMaximum(bar, row, weighted);
    }
  }
}

void EventPattern::drawGlow(LedPanel& panel, float x, float y, float radius,
                            const CRGB& source) {
  if (radius <= 0.1f) return;
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    const float barX = (static_cast<int8_t>(bar) - 2) * barSpacing;
    for (uint16_t row = 0; row < LedConfig::ledsPerBar; ++row) {
      const float distance = sqrtf((barX - x) * (barX - x) +
                                   (static_cast<float>(row) - y) *
                                       (static_cast<float>(row) - y));
      if (distance > radius) continue;
      CRGB weighted = source;
      weighted.nscale8_video(static_cast<uint8_t>(
          constrain((1.0f - distance / radius) * 255.0f, 12.0f, 255.0f)));
      panel.blendBarPixelByMaximum(bar, row, weighted);
    }
  }
}

void EventPattern::drawBarFill(LedPanel& panel, uint8_t bar, uint16_t height,
                               const CRGB& colorValue) {
  if (height >= LedConfig::ledsPerBar) height = LedConfig::ledsPerBar - 1;
  for (uint16_t row = 0; row <= height; ++row) {
    panel.setBarPixel(bar, row, colorValue);
  }
}

CRGB EventPattern::color(uint8_t hue, uint8_t brightness) const {
  CRGB output;
  hsv2rgb_rainbow(CHSV(hue, 230, brightness), output);
  return output;
}

uint32_t EventPattern::nextRandom() {
  randomState_ = randomState_ * 1664525UL + 1013904223UL;
  return randomState_;
}

uint8_t EventPattern::randomByte(uint8_t limit) {
  if (limit == 0) return 0;
  return static_cast<uint8_t>(nextRandom() % limit);
}

float EventPattern::randomFloat(float minimum, float maximum) {
  return minimum + (nextRandom() / 4294967295.0f) * (maximum - minimum);
}

void EventPatternSelector::reset() {
  for (uint8_t index = 0; index < eventPatternCount; ++index) {
    weights_[index] = 1;
  }
  previous_ = EventPatternId::Count;
}

EventPatternId EventPatternSelector::chooseNext() {
  uint16_t totalWeight = 0;
  for (uint8_t index = 0; index < eventPatternCount; ++index) {
    if (static_cast<EventPatternId>(index) != previous_) {
      totalWeight += weights_[index];
    }
  }
  if (totalWeight == 0) return EventPatternId::Shockwave;

  uint16_t roll = static_cast<uint16_t>(random(totalWeight));
  uint8_t selected = 0;
  for (uint8_t index = 0; index < eventPatternCount; ++index) {
    if (static_cast<EventPatternId>(index) == previous_) continue;
    if (roll < weights_[index]) {
      selected = index;
      break;
    }
    roll -= weights_[index];
  }

  for (uint8_t index = 0; index < eventPatternCount; ++index) {
    if (index == selected) {
      weights_[index] = 1;
    } else if (weights_[index] < maximumWeight) {
      ++weights_[index];
    }
  }
  previous_ = static_cast<EventPatternId>(selected);
  return previous_;
}
