#include "patterns/interactive_events.h"

namespace Interactive {
namespace {
using namespace Pinball;
static_assert(LedConfig::barCount == 5 && maxBalls && speedPercent && impactMs &&
              drainMs + finalApproachMs < durationMs, "Check Pinball settings");
static_assert(liftMs && returnMs && liftMs < finalApproachMs,
              "The flipper must release before the last approach ends");

// Each leg names a fixed destination in field[] and the travel time to it.
// The opening ball follows A, with a longer rally before its center drain.
struct Leg { uint16_t ms; Part destination; bool pass = false; };
constexpr Leg pathA[] = {
    {220, MiddleLeft}, {450, UpperLeft}, {350, LowerCenter},
    {250, RightFlipper}, {470, UpperRight}, {310, MiddleRight}, {480, Drain}};
constexpr Leg pathB[] = {
    {160, LeftFlipper, true}, {540, UpperLeft}, {300, MiddleLeft},
    {360, LeftFlipper}, {570, UpperRight}, {400, LowerCenter}, {420, Drain}};
constexpr Leg pathC[] = {
    {340, LowerCenter}, {400, UpperRight}, {290, MiddleRight},
    {370, RightFlipper}, {560, UpperLeft}, {390, LowerCenter}, {390, Drain}};
// Inserted before A's last leg on the initial launch only. Default contact
// times run from 2580 ms through 9800 ms, then the ball exits down bar 3.
constexpr Leg rally[] = {
    {450, RightFlipper}, {510, UpperLeft}, {360, MiddleLeft}, {390, LeftFlipper},
    {510, UpperRight}, {330, MiddleRight}, {360, RightFlipper}, {510, UpperLeft},
    {270, MiddleLeft}, {370, LeftFlipper}, {510, UpperRight}, {460, MiddleRight},
    {260, RightFlipper}, {440, UpperLeft}, {530, LowerCenter}, {330, RightFlipper},
    {470, UpperRight}, {330, MiddleRight}, {280, LowerCenter}};
constexpr Part mirror[PartCount] = {
    UpperRight, UpperLeft, MiddleRight, MiddleLeft, LowerCenter,
    RightFlipper, LeftFlipper, Drain};
constexpr uint8_t opening = 5;
constexpr uint8_t unused = 255;
struct Route { const Leg* legs; uint8_t count, origin; bool mirrored; };
constexpr Route routes[] = {
    {pathA, 7, 1, false}, {pathB, 7, 2, false}, {pathC, 7, 3, false},
    {pathB, 7, 4, true}, {pathA, 7, 5, true}, {pathA, 6, 1, false}};

struct Point { uint8_t bar, row; };
struct Sprite {
  Point core;
  int8_t behind;
  uint8_t color, brightness;
  Part riding;
};

// Height in 1/256 of a stroke. Only actual path contacts drive the hinges.
uint16_t stroke(uint16_t age) {
  if (age < liftMs) return 256UL * age / liftMs;
  age -= liftMs;
  if (age < holdMs) return 256;
  age -= holdMs;
  return age < returnMs ? 256UL * (returnMs - age) / returnMs : 0;
}

struct Lights {
  uint8_t level[PartCount] = {};
  uint16_t lift[2] = {};
  void pulse(Part part, uint16_t age, uint8_t percent) {
    if (age >= impactMs) return;
    const uint8_t value = 255UL * percent * (impactMs - age) / (100UL * impactMs);
    if (value > level[part]) level[part] = value;
  }
};

constexpr uint8_t rowAt(uint8_t depth) {
  return ((100 - depth) * (LedConfig::ledsPerBar - 1) + 50) / 100;
}

// Interpolate only the edges of the two fixed tip masks, in 1/256 LED units.
uint16_t tipTop(uint16_t lift) {
  return rowAt(restingTip.topDepth) * (256 - lift) + rowAt(raisedTip.topDepth) * lift;
}

Point point(Location p) {
  return {uint8_t(p.bar - 1), rowAt(p.depth)};
}

// A whole sprite changes lanes in one frame. Two-lane shots pass through
// the center strip. Cross-flipper shots clear the lower bumper before moving over.
Point between(Point from, Point to, uint16_t age, uint16_t duration) {
  const int delta = int(to.bar) - from.bar;
  const uint32_t progress = 100UL * age;
  int bar = from.bar;
  if (abs(delta) == 2) {
    const bool rising = to.row > from.row;
    if (progress >= (rising ? 75 : 66) * duration) bar = to.bar;
    else if (progress >= (rising ? 47 : 33) * duration) bar += delta > 0 ? 1 : -1;
  } else if (progress >= 50 * duration) {
    bar = to.bar;
  }
  const uint32_t row = uint32_t(from.row) * (duration - age) + uint32_t(to.row) * age;
  return {uint8_t(bar), uint8_t((row + duration / 2) / duration)};
}

// Evaluate at absolute playback time. Replaying the short list also recovers
// collision ages if an LED refresh skips the exact arrival frame.
bool sample(uint8_t path, uint16_t born, uint16_t now, Lights& lights, Sprite& ball) {
  const Route& route = routes[path];
  Point from = {uint8_t(route.origin - 1), 0};
  ball.color = from.bar;
  ball.brightness = coreBrightness;
  ball.riding = PartCount;
  uint16_t start = born;
  uint16_t releaseDelay = 0;
  const uint8_t extra = path == opening ? sizeof(rally) / sizeof(rally[0]) : 0;
  for (uint8_t i = 0; i < route.count + extra; ++i) {
    const Leg& leg = i < route.count ? route.legs[i] : rally[i - route.count];
    const Part part = route.mirrored ? mirror[leg.destination] : leg.destination;
    const Point to = point(field[part]);
    uint16_t end = start + max<uint32_t>(1, uint32_t(leg.ms) * 100 / speedPercent);
    // The lift uses the beginning of the outgoing leg. Its destination
    // keeps the original absolute arrival time, even after several hits.
    start += min<uint16_t>(releaseDelay, end - start - 1);
    releaseDelay = 0;
    const bool rising = to.row > from.row;
    if (end > drainMs) {
      // Descending shots keep their exact position at the cutoff. Rising
      // shots finish at the next visible bumper before turning downward.
      if (!rising) {
        if (now >= drainMs) {
          from = between(from, to, drainMs - start, end - start);
          start = drainMs;
          break;
        }
      } else {
        const uint16_t latest = drainMs + (leg.pass ? finalApproachMs / 3 : finalApproachMs);
        if (end > latest) end = latest;
      }
    }
    if (now < end) {
      ball.core = between(from, to, now - start, end - start);
      ball.behind = rising ? -1 : 1;
      return true;
    }
    if (part == Drain) return false;
    const bool flipper = part == LeftFlipper || part == RightFlipper;
    from = to;
    if (flipper && !leg.pass && end < drainMs) {
      const uint16_t age = now - end;
      uint16_t& lift = lights.lift[part - LeftFlipper];
      // Overlapping hits share the higher stroke on this side only.
      lift = max(lift, stroke(age));
      if (age < liftMs) {
        ball.riding = part;
        ball.core = to;
        ball.behind = -1;
        ball.brightness = 255;
        return true;
      }
      from.row = rowAt(raisedTip.topDepth);
      releaseDelay = liftMs;
    } else if (!leg.pass) {
      lights.pulse(part, now - end, 100);
      if (now - end < contactMs) ball.brightness = 255;
    }
    start = end;
    if (start >= drainMs && !leg.pass) break;
  }
  // All lanes converge on the same drain. Keep the last row visible
  // briefly, even when a frame lands just before the soundtrack finishes.
  const uint16_t finish = durationMs - 25;
  ball.core = between(from, point(field[Drain]), min(now, finish) - start, finish - start);
  ball.behind = 1;
  return true;
}

void drawFlipper(LedPanel& panel, Part part, const Lights& lights, uint8_t fade) {
  const uint16_t lift = lights.lift[part - LeftFlipper];
  // Lift from the current audio accent to full gold without a dip when
  // the accent begins fading during the upstroke.
  const uint8_t accent = lights.level[part];
  const uint8_t amount = accent + (255 - accent) * lift / 256;
  CRGB idle = flipperIdle, raised = flipperHit;
  idle.nscale8(restBrightness);
  raised.nscale8(raisedBrightness);
  CRGB color = CRGB::blend(idle, raised, amount);
  color.nscale8(fade);

  const uint8_t pivot = part == LeftFlipper ? 0 : 4;
  const uint8_t tip = field[part].bar - 1;
  for (int row = rowAt(pivotMask.bottomDepth); row <= rowAt(pivotMask.topDepth); ++row) {
    panel.setBarPixel(pivot, row, color);
  }

  // Fractional edge coverage keeps the moving segment continuous between rows.
  const uint16_t low = rowAt(restingTip.bottomDepth) * (256 - lift) +
                       rowAt(raisedTip.bottomDepth) * lift;
  const uint16_t high = tipTop(lift);
  for (int row = low / 256; row <= (high + 255) / 256; ++row) {
    CRGB pixel = color;
    if (row * 256 < low) pixel.nscale8(255 - (low % 256));
    if (row * 256 > high) pixel.nscale8((high % 256) - 1);
    panel.setBarPixel(tip, row, pixel);
  }
}

void drawField(LedPanel& panel, const Lights& lights, uint16_t now) {
  const uint8_t fade = now <= drainMs ? 255 : 255UL * (durationMs - now) / (durationMs - drainMs);
  drawFlipper(panel, LeftFlipper, lights, fade);
  drawFlipper(panel, RightFlipper, lights, fade);
  for (uint8_t i = 0; i < PartCount; ++i) {
    if (i == LeftFlipper || i == RightFlipper) continue;
    const Point p = point(field[i]);
    CRGB color = CRGB::blend(bumperIdle, bumperHit, lights.level[i]);
    if (i == Drain) color = drainColor;
    color.nscale8(fade);
    panel.setBarPixel(p.bar, p.row, color);
    if (i != Drain) {
      panel.setBarPixel(p.bar, p.row - 1, color);
      panel.setBarPixel(p.bar, p.row + 1, color);
    }
  }
}
}  // namespace

void PinballEvent::begin(uint8_t bar) {
  for (Ball& ball : balls_) ball.path = unused;
  balls_[0] = {launchMs, bar == 0 ? opening : bar};
}

bool PinballEvent::update(LedPanel& panel, uint32_t elapsedMs, int8_t launchBar) {
  panel.clear();
  if (elapsedMs >= durationMs) return true;
  const uint16_t now = constrain(int32_t(elapsedMs) + timingOffsetMs, 0, durationMs);
  Lights lights;
  for (const Cue& cue : cues) {
    if (cue.ms > now) break;
    lights.pulse(cue.part, now - cue.ms, cue.percent);
  }

  Sprite sprites[maxBalls];
  uint8_t count = 0;
  for (Ball& ball : balls_) {
    if (ball.path == unused || now < ball.born) continue;
    if (sample(ball.path, ball.born, now, lights, sprites[count])) ++count;
    else ball.path = unused;
  }
  if (launchBar >= 0 && launchBar < LedConfig::barCount && now < drainMs) {
    Ball* slot = balls_;
    for (Ball& ball : balls_) {
      if (ball.path == unused) { slot = &ball; break; }
      if (ball.born < slot->born) slot = &ball;
    }
    *slot = {now, uint8_t(launchBar)};
    // When all slots were occupied, their sprites are in pool order.
    const uint8_t index = count == maxBalls ? slot - balls_ : count++;
    sample(slot->path, now, now, lights, sprites[index]);
  }

  drawField(panel, lights, now);
  for (uint8_t i = 0; i < count; ++i) {
    Sprite& ball = sprites[i];
    if (ball.riding != PartCount) {
      ball.core.row = (tipTop(lights.lift[ball.riding - LeftFlipper]) + 128) / 256;
    }
    for (uint8_t j = 1; j <= trailLength; ++j) {
      const int row = ball.core.row + j * ball.behind;
      if (row < 0 || row >= LedConfig::ledsPerBar) continue;
      CRGB color = trails[ball.color];
      color.nscale8(trailBrightness >> (j - 1));
      panel.blendBarPixelByMaximum(ball.core.bar, row, color);
    }
  }
  // Draw cores last so another ball's trail can never tint a white core.
  for (uint8_t i = 0; i < count; ++i) {
    const Sprite& ball = sprites[i];
    const uint8_t v = ball.brightness;
    panel.setBarPixel(ball.core.bar, ball.core.row, CRGB(v, v, v));
  }
  return false;
}
}  // namespace Interactive
