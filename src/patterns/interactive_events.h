#pragma once

#include "led/led_panel.h"

namespace Interactive {
// One distance unit is the vertical LED pitch on the 17 x 38 inch panel.
constexpr float top = LedConfig::ledsPerBar - 1;
constexpr float pitch = (17.0f / (LedConfig::barCount - 1)) / (38.0f / top);

namespace Pinball {
constexpr uint8_t maxBalls = 8;
constexpr uint16_t speedPercent = 100;
constexpr uint8_t trailLength = 3;
constexpr uint8_t trailBrightness = 135;
constexpr uint8_t coreBrightness = 235;
constexpr uint16_t impactMs = 150;
constexpr uint16_t contactMs = 36;
constexpr CRGB bumperIdle(0, 85, 59), bumperHit(175, 255, 207);
// Fixed flipper masks in percent down from the top, shared by both sides.
struct FlipperMask { uint8_t topDepth, bottomDepth; };
constexpr FlipperMask pivotMask{76, 84};
constexpr FlipperMask restingTip{88, 96};
constexpr FlipperMask raisedTip{60, 68};
constexpr uint16_t liftMs = 60;
constexpr uint16_t holdMs = 40;
constexpr uint16_t returnMs = 120;
constexpr uint8_t restBrightness = 114, raisedBrightness = 255;
constexpr CRGB flipperIdle(255, 114, 7), flipperHit(255, 234, 153);
constexpr CRGB drainColor(80, 14, 8);
constexpr CRGB trails[] = {
    CRGB(25, 90, 255), CRGB(30, 255, 70), CRGB(255, 154, 12),
    CRGB(255, 22, 178), CRGB(0, 230, 255)};

// Absolute times for the 10.520 s reference recording, after initial fill.
constexpr int16_t timingOffsetMs = 0;  // Positive advances the visuals.
constexpr uint16_t launchMs = 80;
constexpr uint16_t drainMs = 9800;
constexpr uint16_t durationMs = 10520;
constexpr uint16_t finalApproachMs = 280;

// Physical bars 1-5. Depth is measured downwards from the top in percent.
enum Part : uint8_t {
  UpperLeft, UpperRight, MiddleLeft, MiddleRight, LowerCenter,
  LeftFlipper, RightFlipper, Drain, PartCount
};
struct Location { uint8_t bar, depth; };
constexpr Location field[PartCount] = {
    {2, 20}, {4, 20}, {1, 45}, {5, 45}, {3, 60},
    {2, restingTip.topDepth}, {4, restingTip.topDepth}, {3, 100}};

// Independent soundtrack accents. Actual contacts always light their own part.
struct Cue { uint16_t ms; uint8_t percent; Part part; };
constexpr Cue cues[] = {
    {300,70,MiddleLeft}, {750,40,UpperLeft}, {940,40,UpperRight},
    {1820,70,UpperRight}, {2130,100,MiddleRight}, {2580,70,RightFlipper},
    {3250,40,LowerCenter}, {3450,70,MiddleLeft}, {3510,40,MiddleRight},
    {3840,70,LeftFlipper}, {4040,70,UpperLeft}, {4290,40,UpperRight},
    {4680,40,MiddleRight}, {4840,40,LowerCenter}, {4970,40,LeftFlipper},
    {5140,70,UpperRight}, {5550,100,UpperLeft}, {5820,70,MiddleLeft},
    {5890,40,MiddleRight}, {6440,40,LowerCenter}, {6870,40,UpperLeft},
    {7160,100,MiddleRight}, {7680,70,UpperRight}, {7860,100,UpperLeft},
    {8390,40,LowerCenter}, {8720,40,RightFlipper}, {9090,70,UpperLeft},
    {9190,78,UpperRight}, {9370,86,MiddleLeft}, {9520,94,MiddleRight},
    {9670,100,LowerCenter}};
}  // namespace Pinball

class PinballEvent {
 public:
  void begin(uint8_t bar);
  bool update(LedPanel& panel, uint32_t elapsedMs, int8_t launchBar);

 private:
  struct Ball {
    uint16_t born;
    uint8_t path;
  };
  Ball balls_[Pinball::maxBalls];
};

namespace Ripple {
constexpr uint8_t maxRipples = 12;
constexpr float speed = 39.0f;  // LED pitches per second
constexpr float primaryWidth = 2.1f;  // Half-widths in LED pitches
constexpr float secondaryWidth = 2.8f;
constexpr float secondarySpacing = 5.4f;
constexpr float origin = top * 0.5f;
constexpr uint16_t impactMs = 60;
constexpr uint16_t secondaryMs = 250;
constexpr uint16_t fadeMs = 900;
constexpr uint16_t lifespanMs = 1400;
constexpr uint16_t inactivityMs = 4000;
constexpr uint16_t backgroundFadeMs = 240;
constexpr uint8_t backgroundBrightness = 12;
constexpr uint16_t retriggerMs = 0;  // Only the newest pending drop is kept.
constexpr CRGB colors[] = {
    CRGB(45, 100, 255), CRGB(30, 220, 255), CRGB(30, 235, 170),
    CRGB(150, 100, 255), CRGB(245, 65, 190)};
}  // namespace Ripple

class RippleEvent {
 public:
  void begin(uint32_t now);
  void press(uint32_t now);
  bool update(LedPanel& panel, uint32_t now);
  int8_t takeSample(uint32_t now);

 private:
  struct Wave { uint32_t born; uint8_t bar; bool active; };
  Wave waves_[Ripple::maxRipples];
  uint32_t lastPress_, lastSample_;
  uint8_t next_;
  int8_t pending_;
  uint8_t bars_[LedConfig::barCount];
  uint8_t remaining_;
  uint8_t lastBar_ = LedConfig::barCount;
};
}  // namespace Interactive
