#include "patterns/launch_disco_events.h"

#include <math.h>

namespace LaunchDiscoEvents {
namespace {
static_assert(LedConfig::barCount == 5 && LedConfig::ledsPerBar == 60,
              "The two shows use the reference 5 x 60 logical coordinates");

float unit(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
float squared(float v) { return v * v; }

float ease(float from, float to, float value) {
  const float f = unit((value - from) / (to - from));
  return f * f * (3 - 2 * f);
}

// Gaussian falloff. Evaluate exp(-z^2/32) with a short polynomial and
// square four times. Beyond five widths even a white peak rounds to black.
float glow(float delta, float width) {
  const float z = delta / width;
  if (z < -5 || z > 5) return 0;
  const float a = -squared(z) / 32;
  const float e = 1 + a * (1 + a * (.5f + a * (1.f / 6 + a / 24)));
  return squared(squared(squared(squared(e))));
}

// Accumulate one pixel at full precision, clipping only before the final fade.
struct Color {
  float r, g, b;
  void add(const Color& c, float k) {
    r += c.r * k;
    g += c.g * k;
    b += c.b * k;
  }
  void paint(const Color& c, float k) {
    r += (c.r - r) * k;
    g += (c.g - g) * k;
    b += (c.b - b) * k;
  }
  void write(LedPanel& panel, uint8_t lane, uint8_t y, float fade) const {
    const float gain = 255 * fade;
    panel.setBarPixel(lane, y, CRGB(uint8_t(unit(r) * gain + .5f),
                                    uint8_t(unit(g) * gain + .5f),
                                    uint8_t(unit(b) * gain + .5f)));
  }
};

constexpr Color white{1, 1, 1}, ice{.34f, .86f, 1}, gold{1, .63f, .045f};
constexpr Color red{1, .035f, .006f};

// Step through a spatial wave by a fixed angle per LED. Each frame starts
// from its absolute phase, so dropped frames never change the trajectory.
struct Wave {
  float s, c;
  void start(float phase) { s = sinf(phase); c = cosf(phase); }
  void step(float ds, float dc) {
    const float next = s * dc + c * ds;
    c = c * dc - s * ds;
    s = next;
  }
};

struct Spark {
  float y, width, intensity;
  const Color* color;
};

// Only one lane's visible paths are needed at a time. The peak is 15
// simultaneous paths (center lane), including the overlap during exit.
uint8_t sparksForLane(Spark (&sparks)[15], uint8_t lane, uint32_t ms,
                      uint8_t& launchCount) {
  uint8_t n = 0;
  if (ms < 7162) {
    static constexpr uint8_t lanes[] = {0, 4, 1, 3, 0, 4, 3};
    for (int i = 0; i < 28 && n < 15; ++i) {
      const uint32_t start = 1900 + i * 146;
      if (lanes[i % 7] != lane || ms <= start || ms >= start + 1320) continue;
      const float age = (ms - start) / 1000.f;
      sparks[n++] = {(13 + i % 6 * 2.7f - 10 * age) * age, .55f,
                     1 - age / 1.32f, &gold};
    }
  }
  launchCount = n;
  if (ms > 6120) {
    static constexpr uint8_t lanes[] = {2, 1, 3, 0, 4, 2, 1, 3};
    for (int i = 0; i < 57 && n < 15; ++i) {
      const uint32_t start = 6120 + (i * 37 % 71) * 37;
      if (lanes[i % 8] != lane || ms <= start || ms >= start + 3350) continue;
      const float age = (ms - start) / 1000.f;
      const float y = 59 - (13 * i % 43) - age * (3 + i % 6 + 2.15f * age);
      if (y < -5) continue;
      sparks[n++] = {y, .58f + .12f * (i % 3),
                     ease(3.35f, .4f, age) * (.77f + .23f * cosf(11 * age + i)),
                     i % 3 ? &gold : &ice};
    }
  }
  return n;
}

void drawSparks(Color& pixel, int y, const Spark* sparks, uint8_t first, uint8_t end) {
  for (uint8_t i = first; i < end; ++i) {
    const auto& s = sparks[i];
    if (y > s.y - 5 && y < s.y + 5)
      pixel.add(*s.color, glow(y - s.y, s.width) * s.intensity);
  }
}

void paintVehicle(Color& pixel, int d, float q) {
  auto band = [&](float lo, float hi, const Color& color) {
    pixel.paint(color, unit(q - lo + .5f) * unit(hi - q + .5f));
  };
  if (!d && q > -1 && q < 21.1f) {
    band(0, 19, {.85f, .9f, 1});
    band(15.5f, 20, red);
    band(19.3f, 20.6f, {1, .62f, .1f});
    band(10.1f, 14, {.008f, .11f, .28f});
    band(11, 13, {0, .83f, 1});
    band(2, 3.4f, {.16f, .24f, .33f});
    band(-.5f, 1.4f, {.5f, .58f, .71f});
  } else if (d == 1 && q > -.3f && q < 7.8f) {
    band(.2f, 6.2f, {.93f, .024f, .012f});
    band(1.2f, 2.5f, {1, .5f, .085f});
    band(5.6f, 7.3f, {.78f, .87f, 1});
  }
}
}  // namespace

bool rocketLaunch(LedPanel& panel, uint32_t ms) {
  if (ms >= 12000) {
    panel.clear();
    return true;
  }
  const float t = ms / 1000.f;
  const float fade = ease(0, .16f, t) * ease(12, 10.29f, t);
  const float sky = 1 - ease(5, 6, t) + ease(8, 10, t);
  const float pad = 1 - ease(3.3f, 5.2f, t);
  const float beacon = pad * (.24f + .76f * squared(unit(cosf(t * 9))));
  const float clamps = pad * (1 - ease(1.75f, 2.4f, t));
  const float steam = ease(.17f, .42f, t) * (1 - ease(.59f, 2, t));
  const float u = t - 1.69f;
  const float age = u > 0 ? u : 0;
  const float p = t > 2.53f ? t - 2.53f : 0;
  const float h = 9 + squared(p) * (1.37f + .32f * p);
  const float ignition = ease(-.02f, .07f, u);
  const float baseFlash = glow(u - .06f, .097f);
  const float flame = ease(0, .095f, u) * ease(8.6f, 5.4f, u);
  const float trail = ease(7.2f, 5.5f, t) * ease(0, .08f, u);
  const float spread = 1.07f + (age * .49f < 1.1f ? age * .49f : 1.1f)
                       - .38f * ease(3, 4.8f, t);
  const float sideFlame = ease(0, .3f, u) * ease(4, 1.3f, u);
  const float sideWidth = 4.3f + 2 * squared(sinf(12 * t));
  const float v = t - 6.15f;
  const float shock = ease(6, 6.23f, t) * ease(8.65f, 7, t);
  const float topFlash = glow(t - 6.47f, .18f);
  const float cloud = ease(0, .73f, v) * ease(5.72f, 2, v);

  for (uint8_t lane = 0; lane < LedConfig::barCount; ++lane) {
    const int x = lane - 2, d = x < 0 ? -x : x;
    const float vent = steam * glow(d - (.1f + 1.99f * t), .5f);
    const float front = 60 - 29 * v + 4 * d;
    Spark sparks[15];
    uint8_t launchCount;
    const uint8_t count = sparksForLane(sparks, lane, ms, launchCount);

    struct Smoke { float top, weight; Wave wave; } smoke[4];
    uint8_t layers = 0;
    for (int i = 0; i < 4; ++i) {
      const float z = age - .27f * i;
      const float k = ease(0, .4f, z) * ease(5.7f + i * .39f, 3.2f, z);
      if (k <= 0) continue;
      auto& s = smoke[layers++];
      s.top = 3 + z * (3.8f + i * .62f) + d * 1.25f;
      s.weight = k * glow(d - (.5f + i * .27f + z * .49f), .69f);
      s.wave.start(x * 2.3f - z * 3.8f);
    }
    Wave bands, flicker, drift, curl, sway;
    if (trail > 0) {
      bands.start(38 * t + x * .61f);
      flicker.start(29 * t);
    }
    if (cloud > 0) {
      drift.start(v * 4 + x);
      curl.start(-v * 3.1f + x * 2.6f);
      sway.start(v * 1.8f);
    }
    for (uint8_t y = 0; y < LedConfig::ledsPerBar; ++y) {
      Color pixel{.003f, .008f, .031f};
      if (y >= 18) {
        static constexpr uint8_t stars[][2] = {{0, 37}, {4, 47}, {0, 55}, {1, 51}, {1, 34},
            {4, 27}, {3, 56}, {3, 41}, {0, 23}, {4, 18}, {2, 54}, {3, 30}, {0, 48}, {1, 44}, {4, 59}};
        for (unsigned i = 0; i < sizeof(stars) / sizeof(stars[0]); ++i) {
          if (stars[i][0] != lane || stars[i][1] != y) continue;
          pixel = {};
          pixel.add({.35f, .62f, .96f}, (.25f + .14f * sinf(3 * t + i * 2.2f)) * sky);
          break;
        }
      }
      if (d == 2 && y < 19) {
        pixel.add({.05f, .145f, .245f}, pad);
        if (y % 5 == 1) pixel.add({.2f, .425f, .55f}, pad);
      }
      if (d == 2 && (y == 19 || y == 20)) pixel.add(red, beacon);
      if (y <= 1) pixel.add({.26f, .34f, .61f}, pad);
      if (d == 1 && y == 15) pixel.add(gold, clamps);
      if (vent > 0) pixel.add({.69f, .91f, 1.2f}, vent * glow(y - 11 - 4 * t, .85f + t * 1.65f));

      for (uint8_t i = 0; i < layers; ++i) {
        auto& s = smoke[i];
        pixel.add({.38f, .48f, .6f}, s.weight * glow(y - s.top, 1.6f + age * .41f)
                                       * (.68f + .32f * s.wave.c));
        s.wave.step(.71735609f, .69670671f);  // 0.8 radians per row
      }
      const float plume = h - y;
      if (trail > 0) {
        const float ripple = .84f + .11f * bands.s + .05f * flicker.c;
        bands.step(.99166481f, -.12884449f);    // 1.7
        flicker.step(.33498815f, -.94222234f);  // 2.8
        if (plume > -.65f) {
          const float edge = spread * __builtin_sqrtf(unit((plume + .35f) / (h * .7f)));
          const float heat = unit(1.12f - (d - edge) * 1.6f) * ease(-.65f, .06f, plume)
                             * flame * ripple * trail;
          pixel.add({1.13f, .13f, .006f}, heat);
          pixel.add({.94f, .53f, .025f}, heat * unit(edge - d + .16f));
          pixel.add({.68f, .49f, .51f}, heat * unit(edge - d - .74f));
        }
        if (d == 2 && sideFlame > 0)
          pixel.add({1.47f, .51f, .05f}, glow(y, sideWidth) * sideFlame * ripple);
      }
      if (!d && flame > 0)
        pixel.add({1.4f, 1.55f, 1.4f}, ease(-.5f, 0, plume) * glow(plume, 5.1f) * flame);
      // Launch sparks sit behind the vehicle, falling embers in front.
      drawSparks(pixel, y, sparks, 0, launchCount);
      paintVehicle(pixel, d, -plume);
      if (d == 1 && ignition > 0)
        pixel.add({1, .76f, .34f}, glow(1.3f - plume, 1.75f) * ignition);
      if (baseFlash > 0) pixel.add({1.42f, .95f, .59f}, glow(y - 6, 8) * baseFlash);
      if (d == 2) {
        pixel.add(ice, .86f * (glow(y + 3 - (t - 3.84f) * 23, 2.05f)
                               + glow(y + 3 - (t - 4.39f) * 23, 2.05f)));
      }
      if (shock > 0) pixel.add({.95f, .7f, .31f}, glow(y - front, 4.5f) * shock);
      if (topFlash > 0) pixel.add({1.6f, 1.4f, 1.13f}, glow(y - 58, 7) * topFlash);
      if (cloud > 0) {
        const float field = .59f + .2f * drift.s + .17f * curl.c;
        pixel.add({.41f, .62f, .84f}, cloud * glow(x - .36f * sway.s, .58f + .28f * v)
                                      * field * (.27f + .71f * y / 60));
        drift.step(.58914476f, .80802751f);  // 0.63
        curl.step(.24740396f, .96891242f);   // 0.25
        sway.step(.17902957f, .98384369f);   // 0.18
      }
      drawSparks(pixel, y, sparks, launchCount, count);
      pixel.write(panel, lane, y, fade);
    }
  }
  return false;
}

namespace {
// C++ truncates negative quotients. The pickup beats and the lower
// latitudes of the ball need the reference's floor and positive remainder.
int floorInt(float v) {
  const int i = int(v);
  return i - (i > v);
}

int wrap(int n, int period) {
  const int r = n % period;
  return r < 0 ? r + period : r;
}

const Color& palette(int index) {
  static constexpr Color colors[] = {
      {1, .009f, .23f}, {1, .057f, .75f}, {.40f, .035f, 1}, {.02f, .33f, 1},
      {0, .98f, 1}, {.015f, 1, .43f}, {.79f, 1, .008f}, {1, .52f, .018f}, {1, .105f, .011f}};
  return colors[wrap(index, 9)];
}

void floorTiles(Color (&tiles)[4], int lane, int d, float t, int beat, float kick) {
  const float pickup = t < 2 ? .31f + .56f * expf(-8 * (t * 4 - floorInt(t * 4))) : 0;
  for (int row = 0; row < 4; ++row) {
    int index = lane + 2 * row + 2 * beat;
    float level = .34f + .32f * wrap(lane + row + beat, 2) + .39f * kick;
    if (t < 2) {
      level = pickup * ease(.23f + .25f * row, .29f + .25f * row, t);
    } else if (t >= 8) {
      index = 2 * d - 2 * row + beat;
      if (t >= 10)
        level = (.89f + .15f * cosf(lane + row)) *
                ease(11.52f - .22f * row, 10.36f - .06f * row, t);
    } else if (t >= 6) {
      index = 2 * lane - row - 2 * beat;
      level = (wrap(lane + row + beat, 3) ? .89f : .17f) * (.68f + .47f * kick);
    } else if (t >= 4) {
      index = 2 * d + row + beat;
    }
    tiles[row] = {};
    tiles[row].add(palette(index), level);
  }
}

struct MirrorBall {
  float cy, radius, scroll, reflectionX, reflectionY, pulse;
  int section;

  void draw(Color& pixel, float dx, float height, float rr) const {
    static constexpr Color facets[] = {
        {.023f, .06f, .24f}, {.02f, .81f, 1}, {1, .95f, 1}, {.19f, .08f, .55f},
        {.94f, .04f, .57f}, {.18f, .023f, .40f}, {1, .76f, .12f}};
    const float nz = __builtin_sqrtf(1 - rr);
    const float longitude = atan2f(dx, nz + .01f);
    const int row = floorInt((height + 2) * .25f);
    const float seam = unit(height + 2 - 4 * row);
    const float tile = longitude * 1.93f + scroll + .33f * wrap(row, 2);
    const int column = floorInt(tile);
    const float intensity = (.61f + .39f * nz) * pulse *
        (.40f + .6f * ease(.01f, .32f, tile - column)) * (.05f + .95f * seam);
    pixel = {};
    pixel.add(facets[wrap(column + 3 * row + section, 7)], intensity);
    const float spec = glow(longitude - reflectionX, .27f) *
                       glow(height / radius - reflectionY, .42f);
    pixel.add({.73f, .81f, .95f}, spec * (.08f + .92f * seam));
    pixel.add({.36f, .76f, 1.07f}, glow(rr - 1, .105f));
  }
};
}  // namespace

bool discoParty(LedPanel& panel, uint32_t ms) {
  if (ms >= 12780) {
    panel.clear();
    return ms >= 13000;  // Leave the last 220 ms of audio intact.
  }
  const float t = ms / 1000.f;
  const float fade = ease(12.78f, 10.45f, t) * ease(.04f, .24f, t);
  // Beat zero is exactly 2000 ms. Use the integer grid at the boundaries.
  const int beat = int(ms / 500) - 4;
  const float phase = (ms % 500) / 500.f;
  const float kick = expf(-5.9f * phase);
  const float opening = ease(1.44f, 1.98f, t);
  const float power = opening * ease(10.97f, 10.12f, t);
  MirrorBall ball{
      41 + 34 * (1 - ease(.20f, 1.54f, t)) + 2.2f * glow(t - 1.93f, .173f)
          - .9f * glow(t - 1.56f, .14f) + 23 * ease(11.25f, 12.85f, t),
      16.45f + .20f * kick * opening,
      t * 3.84f + ease(9, 10, t) * 1.26f + ease(10, 12, t) * 1.4f,
      .64f * sinf(4.32f * t), .31f * cosf(5 * t), .93f + .16f * kick,
      int(ms / 2000)};
  // In the double-precision reference the bounce stays just above row 41
  // until 3358 ms. Preserve the side of the tile seam when float rounds down.
  if (ms > 1930 && ms < 3358 && ball.cy <= 41) ball.cy = 41.000004f;
  constexpr float pi = 3.14159265f;
  const float slope = t < 6 ? 1.08f + .95f * sinf(pi * (t - 2) * .97f)
                            : 1.57f * cosf((t - 6) * pi * 1.32f);
  const float beamTop = 54 + 4 * sinf(5 * t);
  const float ring = 67 * (t - 10.15f);
  const float rainbow = ease(10.14f, 10.24f, t) * 1.04f;
  const float accent = glow(t - 10.2f, .068f) * .9f;

  static constexpr uint16_t cues[] = {1500, 2000, 2500, 3500, 4500, 5500, 6500, 7000,
                               7500, 8500, 9000, 9250, 9500, 9750, 10000, 10180};
  static constexpr int8_t centers[][2] = {{-1, 8}, {1, 2}, {0, -6}, {-1, 1}, {1, 7}, {0, 10}, {1, -5}};
  // At most three glints overlap in the 640 ms cue window.
  struct Glint { int x; float y, level; } glints[3];
  uint8_t flashes = 0;
  for (unsigned i = 0; i < sizeof(cues) / sizeof(cues[0]) && flashes < 3; ++i) {
    const int age = int(ms) - cues[i];
    if (age < -320 || age > 320) continue;
    glints[flashes++] = {centers[i % 7][0], ball.cy + centers[i % 7][1],
                         1.12f * glow(age - 45, 69)};
  }

  for (uint8_t lane = 0; lane < LedConfig::barCount; ++lane) {
    const int x = lane - 2, d = x < 0 ? -x : x;
    Color tiles[4];
    floorTiles(tiles, lane, d, t, beat, kick);
    const float dx = x * 7.45f / ball.radius;
    const float topLight = (glow(x - 1.95f, .33f) + glow(x + 1.95f, .33f)) * power;
    float cross[3];
    for (uint8_t i = 0; i < flashes; ++i) cross[i] = glow(x - glints[i].x, 1.3f);

    // Pickups repeat a given lane no sooner than 500 ms apart.
    struct Pickup { float y, level; int color; } pickups[2];
    uint8_t sweeps = 0;
    static constexpr uint8_t distances[] = {0, 1, 2, 1, 0, 1, 2}, colors[] = {4, 1, 7, 4, 1, 6, 3};
    for (int i = 0; i < 7 && sweeps < 2; ++i) {
      const int age = int(ms) - (i + 1) * 250;
      if (age < 0 || age >= 800 || distances[i] != d) continue;
      pickups[sweeps++] = {age * .083f, ease(800, 130, age), colors[i]};
    }

    for (uint8_t y = 0; y < LedConfig::ledsPerBar; ++y) {
      const float height = y - ball.cy;
      const float rr = squared(dx) + squared(height / ball.radius);
      Color pixel{};
      // The solid sphere and dark halo fully replace the lights behind them.
      if (rr <= 1) {
        ball.draw(pixel, dx, height, rr);
      } else if (rr < 1.41f) {
        pixel = {.004f, .006f, .038f};
      } else if (!d && height > 16) {
        pixel = {.29f, .37f, .5f};
      } else {
        if (y < 20 && y % 5 < 4) {
          pixel = tiles[y / 5];
        } else {
          pixel.add({.52f, .035f, 1}, .075f * glow(height, 18));
          for (uint8_t i = 0; i < sweeps; ++i) {
            const auto& p = pickups[i];
            pixel.add(palette(p.color), p.level * glow(y - p.y, 3.3f));
          }
        }
        if (power > 0) {
          if (y > 18 && y < 43) {
            const float axis = slope * (41 - y) / 21;
            const float beam = ease(18, 20, y) * ease(43, 32, y) * power * (.47f + .55f * kick);
            pixel.add(palette(beat), glow(x + axis, .32f) * beam);
            pixel.add(palette(beat + 4), glow(x - axis, .32f) * beam);
          }
          if (d == 2) pixel.add(white, .88f * power * glow(y - 20 - phase * 38, 2.1f));
          if (topLight > 0) pixel.add(palette(beat + 6), topLight * glow(y - beamTop, 1.5f));
        }
      }

      for (uint8_t i = 0; i < flashes; ++i) {
        const auto& g = glints[i];
        const float delta = y - g.y;
        const float vertical = x == g.x ? glow(delta, 4.5f) : 0;
        pixel.add(white, g.level * (vertical + cross[i] * glow(delta, .85f)));
      }
      if (accent > 0 || (rainbow > 0 && ring < 80)) {
        const float distance = __builtin_sqrtf(squared(x * 7.04f) + squared(height));
        pixel.add(palette(int(distance / 5) + 3), glow(distance - ring, 2.67f) * rainbow);
        pixel.add(white, accent * glow(distance, 13));
      }
      pixel.write(panel, lane, y, fade);
    }
  }
  return false;
}
}  // namespace LaunchDiscoEvents
