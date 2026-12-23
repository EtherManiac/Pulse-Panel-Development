#include "apps/pattern_preview/new_music_patterns.h"

#include <math.h>
#include "config/eq_blend_config.h"

namespace {
constexpr float tau = 6.283185307f;
inline float sat(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
inline float squared(float v) { return v * v; }
inline float smooth(float v) {
  v = sat(v);
  return v * v * (3 - 2 * v);
}
inline float fract(float v) {
  const float f = v - static_cast<int32_t>(v);
  return f < 0 ? f + 1 : f;
}
// FastLED's integer sine avoids a libm call per LED. Wrap before converting.
inline float wave(float radians) {
  const int32_t phase = static_cast<int32_t>(fract(radians / tau) * 65536.0f);
  return sin16(static_cast<uint16_t>(phase)) * (1.0f / 32645.0f);
}
inline float cosine(float radians) { return wave(radians + tau * .25f); }
// Compact Gaussian approximation, zero outside three standard deviations.
inline float glow(float z) {
  const float r = z * z;
  return r < 9 ? squared(squared(1.0f - .1f * r)) : 0;
}
inline float decay(float z) { return 1.0f / squared(squared(1.0f + .25f * z)); }
inline void add(CRGB& pixel, CRGB color, float amount) {
  if (amount > 0) pixel += color.nscale8(static_cast<uint8_t>(255 * sat(amount)));
}
inline float pos(uint8_t row) { return row * (1.0f / (LedConfig::ledsPerBar - 1)); }
inline float column(uint8_t bar) { return (int(bar) - 2) * .5f; }

constexpr CRGB lime(188,255,35), gold(255,204,46), magenta(250,44,184);
constexpr CRGB violet(140,35,238), cream(255,245,174), teal(10,205,172);

void renderAuroraBorealis(LedPanel& panel, float t) {
  constexpr CRGB hems[] = {{0,148,48}, {3,55,166}, {244,50,156}};
  constexpr CRGB folds[] = {{49,178,15}, {49,22,155}, {255,83,60}};
  constexpr CRGB rays[] = {{8,102,21}, {4,18,108}, {181,42,120}};
  constexpr CRGB glints[] = {{28,144,59}, {22,86,178}, {215,255,211}};
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    // One phase per curtain, traveling across all five columns.
    struct Curtain { float height, twist, light, fold, ray, fall; } layer[3];
    for (int j = 0; j < 3; ++j) {
      const float p = t*(.85f+.08f*j) - column(b)*(1.85f+.14f*j) + j*1.4f;
      layer[j] = {.28f+.24f*j+.14f*wave(p)+.08f*wave(2*p+.7f),
                  .10f*wave(p*1.1f+1.4f), .57f+.43f*squared(cosine(p+.7f)),
                  .20f+.40f*squared(cosine(p)), .10f+.13f*squared(cosine(p*2.1f)),
                  1.f/(.13f+.04f*cosine(p))};
    }
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      CRGB rgb(0,0,0);
      add(rgb, {2,11,55}, .11f*glow((y-.10f)/.18f));
      for (int j = 0; j < 3; ++j) {
        const Curtain& c = layer[j];
        const float d = c.height-y;
        const float tail = d > 0 ? decay(d*c.fall) : 0;
        add(rgb, hems[j], (.60f*tail+.76f*glow(d/.022f))*c.light);
        add(rgb, folds[j], glow((d+c.twist)/.022f)*c.fold);
        add(rgb, glints[j], .35f*glow(d/.009f));
        add(rgb, rays[j], tail*c.ray);
      }
      panel.setBarPixel(b, i, rgb);
    }
  }
}

// The meter clears valid on pause, track reset or >200 ms without samples.
const MusicAnalysis* liveMusic(const VisualContext& context) {
  const auto* m = context.audio.music;
  return context.audio.trackPlaying && m && m->valid ? m : nullptr;
}

struct LiquidPalette {
  CRGB depth, surface, foam, crest, bubble;
};
constexpr LiquidPalette liquids[] = {
    {{17,85,207}, {22,208,191}, {164,255,221}, {39,170,255}, {82,229,255}},
    {{133,13,49}, {255,109,6}, {255,243,163}, {255,63,8}, {255,169,37}},
    {{9,85,59}, {89,226,12}, {222,255,144}, {0,200,87}, {161,255,56}},
    {{73,9,171}, {216,26,218}, {255,206,255}, {152,47,255}, {252,115,255}},
    {{153,5,52}, {255,46,108}, {255,209,169}, {255,79,40}, {255,157,124}},
    {{38,26,174}, {83,127,255}, {200,241,255}, {80,62,255}, {126,197,255}},
};
constexpr uint8_t liquidCount = sizeof(liquids)/sizeof(liquids[0]);

void renderLiquidChamber(LedPanel& panel, float t, const MusicAnalysis* m,
                         const LiquidPalette& palette) {
  const float bass = m ? sat(m->bassLevel) : 0;
  const float level = .48f+.075f*wave(t*2.6f)+.072f*bass;
  const float slope = (.17f+.075f*bass)*wave(t*2.15f);
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    const float h = level+slope*x+.12f*wave(x*2.8f+t*2.3f);
    const float crest = .28f+.14f*wave(t*3+x*3);
    float bubble[3], height[3];
    for (int j = 0; j < 3; ++j) {
      bubble[j] = .4f*glow((x-wave(t*.9f+j*2.4f))/.34f);
      height[j] = .075f+.30f*fract(.60f*(t*.29f+j*.41f));
    }
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i), d = h-y;
      if (d < -.051f) break;
      const float fill = smooth(d/.035f);
      CRGB rgb(0,0,0);
      add(rgb, palette.depth, fill*(.33f+.42f*smooth(d/.45f)));
      add(rgb, palette.surface, fill*(.12f+.36f*glow(d/.18f)));
      add(rgb, palette.foam, glow(d/.017f)*(.65f+.35f*bass));
      add(rgb, palette.crest, fill*glow((d-.08f)/.029f)*crest);
      for (int j = 0; j < 3; ++j)
        add(rgb, palette.bubble, fill*bubble[j]*glow((y-height[j])/.018f));
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderBeatReactor(LedPanel& panel, uint32_t now, const uint32_t* hit,
                       const uint8_t* hitBass, uint8_t count, uint8_t color) {
  constexpr CRGB colors[] = {{255,63,40}, {255,150,25}, {232,35,126},
                             {100,44,235}, {23,145,255}, {18,235,182}};
  struct Ring { float radius, body, edge; } rings[3];
  float pulse = 0;
  for (uint8_t j = 0; j < count; ++j) {
    const float age = (now-hit[j])*.001f;
    const float bass = hitBass[j]/255.f;
    rings[j] = {age*1.48f, decay(age*1.7f)*(.68f+.32f*bass),
                decay(age*2.8f)*(.35f+.38f*bass)};
    if (!j) pulse = decay(age*10)*(.4f+.5f*bass);
  }
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float dx2 = squared(column(b)*.63f);
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float d = sqrtf(dx2+squared((pos(i)-.5f)*1.22f));
      CRGB rgb(0,0,0);
      add(rgb, {47,26,160}, .17f*glow(d/.34f));
      for (uint8_t j = 0; j < count; ++j) {
        const float gap = d-rings[j].radius;
        if (fabsf(gap) > .20f) continue;
        add(rgb, colors[(color+6-j)%6], glow(gap/.066f)*rings[j].body);
        add(rgb, {195,243,255}, glow(gap/.028f)*rings[j].edge);
      }
      add(rgb, {180,240,255}, glow(d/.17f)*pulse);
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderDualCurrents(LedPanel& panel, float t, float bass, float wide) {
  const float heat = .08f+.84f*bass, chill = .08f+.84f*wide;
  const float crossing = .27f+1.05f*(bass < wide ? bass : wide);
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    const float up = fract((.12f*x-.55f*t)*1.48f);
    const float down = fract((.71f*t-.18f*wave(x*2.3f+t))*2.05f);
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      const float warm = squared(.5f+.5f*cosine(tau*(up+y*1.48f)));
      const float v = sat(.5f+.5f*cosine(tau*(down+y*2.05f)));
      const float cool = squared(v)*sqrtf(v);
      CRGB rgb(0,0,0);
      add(rgb, {255,111,15}, warm*heat);
      add(rgb, {12,211,245}, cool*chill);
      add(rgb, {227,230,255}, warm*cool*crossing);
      panel.setBarPixel(b, i, rgb);
    }
  }
}

template <size_t N>
CRGB ramp(float v, const CRGB (&palette)[N]) {
  const float u = sat(v)*(N-1);
  const uint8_t j = static_cast<uint8_t>(u);
  if (j >= N-1) return palette[N-1];
  return CRGB::blend(palette[j], palette[j+1], static_cast<uint8_t>((u-j)*255));
}

void renderIridescentLiquid(LedPanel& panel, float t) {
  constexpr CRGB film[] = {lime, teal, {150,255,76}, gold, magenta, violet,
                           {220,75,156}, lime};
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    const float a = 3.5f*x-t*.57f, c = t*.9f-2.1f*x;
    const float offset = .17f*wave(x*2.8f+t*.44f);
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      const float v = y*1.45f+.28f*wave(a+3.5f*y)+.17f*cosine(c+9*y)+offset;
      CRGB rgb = ramp(fract(v), film);
      rgb.nscale8(static_cast<uint8_t>(198+56*squared(cosine(tau*v*2))));
      add(rgb, cream, .34f*glow(wave(tau*(v*1.7f+.1f))/.18f));
      rgb.nscale8(static_cast<uint8_t>(255-168*glow(wave(tau*(v+.19f))/.15f)));
      panel.setBarPixel(b, i, rgb);
    }
  }
}

// Approximate atan2 over one octant, then reflect. The angle is only needed
// inside the moving reaction zone, for the five- and eight-lobed fronts.
float polarAngle(float x, float y) {
  const float ax = fabsf(x), ay = fabsf(y);
  if (ax+ay < .0001f) return 0;
  const float r = ax > ay ? ay/ax : ax/ay;
  float a = r*(tau*.125f+.273f*(1-r));
  if (ay > ax) a = tau*.25f-a;
  if (x < 0) a = tau*.5f-a;
  return y < 0 ? -a : a;
}

void renderChemicalReaction(LedPanel& panel, uint32_t ms) {
  constexpr uint32_t intervalMs = 2800;
  constexpr float sx[] = {-1,1,-.5f,1}, sy[] = {.14f,.79f,.56f,.10f};
  const float t = ms*.001f;
  struct Site { float x, y, age, strength; } sites[2];
  // The previous seed is already propagating on entry. Each lives two intervals.
  for (int j = 0; j < 2; ++j) {
    const uint8_t n = (ms/intervalMs+4-j)%4;
    const float age = (ms%intervalMs+j*intervalMs)*.001f;
    sites[j] = {sx[n], sy[n], age, smooth(age/.22f)};
  }
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      float product = 0, front = 0, rim = 0;
      for (const Site& site : sites) {
        const float dx = (x-site.x)*.48f, dy = y-site.y;
        const float d = sqrtf(dx*dx+dy*dy);
        const float time = site.age-d/.26f;
        if (time < -.58f || time > 3.47f) continue;
        const float angle = polarAngle(dx,dy);
        const float warp = .045f*wave(5*angle+site.age*1.6f)
                         + .022f*cosine(8*angle-site.age*1.3f);
        const float a = time-warp*smooth(d/.1f)/.26f;
        front = fmaxf(front, glow(a/.105f)*site.strength);
        rim = fmaxf(rim, glow((a-.19f)/.105f)*site.strength);
        product = fmaxf(product, smooth(a/.28f)*smooth((3.2f-a)/.9f));
      }
      CRGB rgb(0,0,0);
      if (product < 1) {
        const float texture = .70f+.30f*squared(cosine(11*y+x*3.5f-t*.8f));
        add(rgb, {101,239,14}, (1-product)*texture*.80f);
        add(rgb, {10,206,116}, (1-product)*(.07f+.23f*glow(wave(8*y-1.9f*x+t*.45f)/.35f)));
      }
      if (product > 0) {
        add(rgb, {155,30,235}, product*(.55f+.35f*squared(cosine(9*y-3*x+t*.65f))));
        add(rgb, {250,36,188}, product*glow(wave(9*y+3*x-t*.7f)/.26f)*.39f);
      }
      add(rgb, {255,163,20}, rim*.70f);
      add(rgb, {255,250,133}, front*.92f);
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderShiftingDunes(LedPanel& panel, float t) {
  constexpr CRGB sand[] = {{71,21,112}, {143,51,148}, {231,114,110}, {255,184,54},
                           {255,232,134}, {204,95,62}, {92,30,131}};
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    const float slope = .38f*x+.10f*cosine(x*4.5f+t*.66f)-t*.105f;
    const float wind = x*2.8f-t*.52f;
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      const float v = fract(y*2.95f+slope+.26f*wave(wind+4*y));
      CRGB rgb = ramp(v, sand);
      rgb.nscale8(static_cast<uint8_t>(198+56*squared(cosine(v*tau))));
      add(rgb, cream, .56f*glow((v-.67f)/.035f));
      rgb.nscale8(static_cast<uint8_t>(255-140*glow((v-.075f)/.075f)));
      panel.setBarPixel(b, i, rgb);
    }
  }
}

constexpr uint32_t cycleMs = 6000;
float growthEnvelope(uint32_t ms, float rise, float fall) {
  const float u = float(ms%cycleMs)/cycleMs;
  return smooth(fminf(u/rise,(1-u)/fall));
}

void renderBioluminescentGrowth(LedPanel& panel, uint32_t ms) {
  constexpr float heights[] = {.69f,.88f,.99f,.89f,.72f};
  const float extent = growthEnvelope(ms,.55f,.30f);
  const float phase = ms*.0007f;
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b), root = .06f+fabsf(x)*.13f;
    const float span = sat(heights[b]+.06f*wave(phase+b))-root;
    const float top = root+span*extent;
    struct Bloom { float center, widthInv, power; } blossoms[3];
    for (int j = 0; j < 3; ++j) {
      const float f = (j+1)*.25f, open = smooth((extent-f)/.22f);
      const float size = (.10f+.025f*wave(phase+b+j))*open;
      blossoms[j] = {root+span*f+size*.55f, 1.f/(.022f+size*.47f), open*.86f};
    }
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i);
      CRGB rgb(0,0,0);
      add(rgb, {37,232,110}, glow((y-.045f)/.055f)*(.65f+.35f*extent));
      add(rgb, {20,180,72}, smooth((root+.04f-y)/.05f)*extent*.42f);
      const float stem = smooth((y-root)/.04f)*smooth((top-y)/.055f);
      add(rgb, {20,180,72}, stem*(.55f+.45f*squared(wave(12*y-phase*1.5f+x*2))));
      add(rgb, {90,40,126}, glow((y-(root+top)*.5f)/.16f)*extent*.35f);
      for (int j = 0; j < 3; ++j) {
        const Bloom& flower = blossoms[j];
        const float bloom = glow((y-flower.center)*flower.widthInv)*flower.power;
        // Shade the stem beneath the petals so green and pink retain their hue.
        rgb.nscale8(static_cast<uint8_t>(255-215*bloom));
        add(rgb, (b+j)%2 ? CRGB(186,255,55) : CRGB(245,65,190), bloom);
      }
      add(rgb, lime, glow((y-top)/.033f)*extent*.96f);
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderCrystalGrowth(LedPanel& panel, uint32_t ms) {
  constexpr CRGB facets[] = {lime, {63,214,157}, gold, {251,151,74}, magenta,
                             {194,69,225}, {115,62,192}};
  const float growth = growthEnvelope(ms,.62f,.29f);
  const float origin = (ms/cycleMs)%2 ? .79f : .20f;
  const float drift = .23f*wave(ms*.00055f);
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const int side = int(b)-2;
    const float tilt = fabsf(column(b)+drift)*.055f;
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float d = fabsf(pos(i)-origin)+tilt;
      const float edge = growth*.84f-d;
      if (edge < -.069f) continue;
      const int stratum = static_cast<int>(d/.047f);
      const int facet = ((2*stratum+3*side+14)%14)/2;
      const float body = smooth(edge/.035f);
      CRGB rgb(0,0,0);
      add(rgb, facets[facet], body*(stratum%3 == 1 ? .68f : 1.f));
      add(rgb, cream, glow((d-stratum*.047f-.004f)/.007f)*body*.43f);
      add(rgb, {250,255,162}, glow(edge/.023f)*growth*.93f);
      if ((stratum+side)%5 == 0)
        rgb.nscale8(static_cast<uint8_t>(255-148*body));
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderAtmosphericStorm(LedPanel& panel, float t) {
  const float cx = .95f*wave(t*.48f-1);
  const float sun = .60f+.40f*squared(wave(t*.86f));
  float shafts[3];
  for (int j = 0; j < 3; ++j)
    shafts[j] = sun*(.34f+.16f*squared(cosine(t*.8f+j)));
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float x = column(b);
    const float base = .69f+.11f*wave(x*2.5f-t*.63f)+.065f*wave(x*6.1f-t*.94f)
                       +.035f*cosine(x*10+t*.55f);
    const float opening = glow((x-cx)/.32f)*sun;
    const float horizon = .14f+.045f*wave(x*4+t*.55f);
    const float streak = .33f+.22f*squared(wave(3.7f*x+t*.6f));
    const float rain1 = fract((t*.70f+x*.21f)/.28f);
    const float rain2 = fract((t*.91f-x*.12f+.13f)/.43f);
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      const float y = pos(i), d = base-y;
      CRGB rgb(0,0,0);
      if (d < 0) {
        const float cloud = smooth(-d/.075f);
        add(rgb, {95,25,158}, cloud*(.38f+.27f*squared(cosine(8*y+3*x-t*.6f))));
        add(rgb, {231,51,165}, cloud*glow((d+.09f)/.07f)*.66f);
      }
      add(rgb, {163,62,235}, glow(d/.024f)*.64f);
      add(rgb, {255,241,155}, glow(d/.047f)*opening*.95f);
      add(rgb, {255,170,43}, glow((d+.075f)/.065f)*opening*.85f);
      if (d > 0) {
        const float light = smooth(d/.05f)*decay(d*1.8f);
        const float widthInv = 1.f/(.11f+.18f*d);
        float rays = 0;
        for (int j = 0; j < 3; ++j) {
          const float axis = cx+(j-1)*(.12f+.28f*d)+.30f*d;
          rays += glow((x-axis)*widthInv)*shafts[j];
        }
        add(rgb, {255,186,48}, light*rays);
        const float a = fract(y/.28f+rain1)*.28f;
        const float c = fract(y/.43f+rain2)*.43f;
        const float rain = smooth(d/.045f);
        add(rgb, {173,73,240}, smooth((.082f-a)/.017f)*smooth(a/.015f)*rain*streak);
        add(rgb, {245,110,219}, smooth((.07f-c)/.012f)*smooth(c/.018f)*rain*.53f);
        add(rgb, {68,28,116}, smooth((horizon-y)/.04f)*.64f);
        add(rgb, {181,53,132}, glow((y-horizon)/.02f)*.48f);
      }
      panel.setBarPixel(b, i, rgb);
    }
  }
}

void renderSpectralRefraction(LedPanel& panel, uint32_t ms) {
  constexpr CRGB spectrum[] = {{255,156,38}, {241,255,43}, {53,246,101},
                               {10,211,207}, {88,117,255}, {184,51,247}, {255,57,182}};
  // sin(pi*x)^1.1 at the five fixed bar positions.
  constexpr float wedge[] = {0,.683f,1,.683f,0};
  const float t = ms*.001f, u = float(ms%cycleMs)/cycleMs;
  const float direction = (ms/cycleMs)%2 ? -1.f : 1.f;
  const float sweep = wave(tau*.5f*u);
  const float separation = .23f+.03f*wave(t*.8f);
  for (uint8_t b = 0; b < LedConfig::barCount; ++b) {
    const float spread = (.02f+.6f*wedge[b])*(.7f+.3f*sweep);
    // Ease the phase tilt through zero as the next pass reverses.
    const float tilt = column(b)*direction*smooth(sweep*4);
    const float center = .50f+.15f*wave(t*1.4f+1+tilt);
    const float widthInv = 1.f/(.055f+spread*.37f);
    const float k = sat(1-spread/.26f);
    const uint8_t white = static_cast<uint8_t>(255*k*sqrtf(k));
    for (uint8_t i = 0; i < LedConfig::ledsPerBar; ++i) {
      CRGB rgb(2,1,4);
      for (int j = -1; j <= 1; j += 2) {
        const float z = (pos(i)-center-j*separation)*widthInv;
        if (fabsf(z) >= 1.42f) continue;
        const float body = smooth((1.42f-fabsf(z))/.37f);
        const CRGB beam = CRGB::blend(ramp((z+1)*.5f,spectrum), {255,252,221}, white);
        add(rgb, beam, body*.91f);
        add(rgb, cream, glow((fabsf(z)-1.03f)/.11f)*.40f*body);
      }
      panel.setBarPixel(b, i, rgb);
    }
  }
}

}  // namespace

void NewMusicPattern::chooseLiquidPalette() {
  // Draw once per selection, skipping the previous palette on a replay.
  if (liquidPalette_ >= liquidCount) {
    liquidPalette_ = random(liquidCount);
  } else {
    liquidPalette_ = (liquidPalette_ + 1 + random(liquidCount-1)) % liquidCount;
  }
}

void NewMusicPattern::BeatMotion::advanceWholeBeat(uint32_t ms, const MusicAnalysis* m) {
  const bool bass = m && m->bassOnset;
  const bool wide = m && m->widebandOnset;
  const bool accent = (bass && !bassHigh) ||
                      (wide && !wideHigh && m->bassLevel < .10f);
  bassHigh = bass;
  wideHigh = wide;
  if (!m || m->level <= .01f) {
    anchored = false;
    return;
  }

  // The meter publishes BPM only while its clock is locked. Start on an
  // accent, then schedule from the previous whole beat, never an EQ tick.
  const bool locked = m->bpm >= EqBlendConfig::minimumBpm &&
                      m->bpm <= EqBlendConfig::maximumBpm &&
                      m->confidence >= EqBlendConfig::holdConfidence;
  const uint32_t age = ms-hits[0];
  uint32_t launch = ms;
  if (!anchored) {
    // A brief signal dropout must not let a subdivision retrigger the pulse.
    if (!accent || (count && age < period)) return;
    period = locked ? uint32_t(60000.f/m->bpm+.5f) : 500;
    anchored = true;
  } else if (locked) {
    if (age < period) return;
    const uint32_t late = age % period;
    // Follow an actual accent within half a sample window of the prediction.
    // Otherwise preserve the scheduled time rather than accumulating frame lag.
    if (!accent || late > 10) launch -= late;
    const uint32_t target = uint32_t(60000.f/m->bpm+.5f);
    period = (3*period + target + 2)/4;
  } else {
    // With no tempo lock, require a distinct accent near or after the next
    // expected beat. Ignore rapid offbeats and never invent silent hits.
    if (!accent || age < 400 || age < period*9/10) return;
    period = age > 1000 ? 500 : (period + 2*age)/3;
  }

  if (count) flow += .5f;
  hitBass[2] = hitBass[1];
  hitBass[1] = hitBass[0];
  hitBass[0] = static_cast<uint8_t>(255*sat(m->bassLevel));
  hitWide = static_cast<uint8_t>(255*sat(m->widebandLevel));
  push(launch);
}

void NewMusicPattern::BeatMotion::push(uint32_t ms) {
  hits[2] = hits[1];
  hits[1] = hits[0];
  hits[0] = ms;
  if (count) color = (color+1)%6;
  if (count < 3) ++count;
}

void NewMusicPattern::renderPlaylistVisual(LedPanel& panel, const VisualContext& context,
                                     uint32_t elapsedMs) {
  const float t = elapsedMs * .001f;
  if (id_ == NewMusicPatternId::BeatReactor || id_ == NewMusicPatternId::DualCurrents) {
    beat_.advanceWholeBeat(elapsedMs, liveMusic(context));
  }
  switch (id_) {
    case NewMusicPatternId::AuroraBorealis:
      renderAuroraBorealis(panel, t);
      break;
    case NewMusicPatternId::LiquidChamber:
      renderLiquidChamber(panel, t, liveMusic(context), liquids[liquidPalette_]);
      break;
    case NewMusicPatternId::BeatReactor:
      renderBeatReactor(panel, elapsedMs, beat_.hits, beat_.hitBass,
                        beat_.count, beat_.color);
      break;
    case NewMusicPatternId::DualCurrents: {
      // One opposed sweep per beat. Ease to rest before the next launch.
      const float u = beat_.count
          ? sat(float(elapsedMs-beat_.hits[0])/(.85f*beat_.period)) : 0;
      const float remaining = squared(1-u);
      const float strength = (.24f+.76f*remaining)/255.f;
      renderDualCurrents(panel, beat_.flow+.5f*(1-remaining),
                         beat_.hitBass[0]*strength, beat_.hitWide*strength);
      break;
    }
    case NewMusicPatternId::IridescentLiquid:
      renderIridescentLiquid(panel, t);
      break;
    case NewMusicPatternId::ChemicalReaction:
      renderChemicalReaction(panel, elapsedMs);
      break;
    case NewMusicPatternId::ShiftingDunes:
      renderShiftingDunes(panel, t);
      break;
    case NewMusicPatternId::BioluminescentGrowth:
      renderBioluminescentGrowth(panel, elapsedMs);
      break;
    case NewMusicPatternId::CrystalGrowth:
      renderCrystalGrowth(panel, elapsedMs);
      break;
    case NewMusicPatternId::AtmosphericStorm:
      renderAtmosphericStorm(panel, t);
      break;
    case NewMusicPatternId::SpectralRefraction:
      renderSpectralRefraction(panel, elapsedMs);
      break;
    default: break;
  }
}
