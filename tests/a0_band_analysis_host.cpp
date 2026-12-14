#include "audio/a0_band_analysis.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>

static A0BandAnalysis::Window analyzeTone(float frequencyHz, uint32_t& gaps) {
  A0BandAnalysis analysis;
  A0BandAnalysis::Window window;
  A0BandAnalysis::Window latest;
  bool haveWindow = false;
  for (uint32_t i = 0; i < 1536; ++i) {
    const float phase = 2.0f * 3.14159265358979323846f * frequencyHz * i / 4000.0f;
    const uint16_t sample = static_cast<uint16_t>(2048.0f + 700.0f * sinf(phase));
    if (analysis.process(sample, i + 1U, i * 250U, window)) {
      latest = window;
      haveWindow = true;
    }
  }
  assert(haveWindow);
  gaps = analysis.sequenceGaps() + analysis.timestampGaps();
  return latest;
}

int main() {
  // DC-only input must be rejected by the stable first-order DC blocker.
  A0BandAnalysis dc;
  A0BandAnalysis::Window window;
  for (uint32_t i = 0; i < 512; ++i) {
    assert(!dc.process(2048, i + 1U, i * 250U, window) ||
           window.broadbandRms < 1.0f);
  }

  const float tones[] = {50.0f, 110.0f, 220.0f, 450.0f, 900.0f};
  for (uint8_t expected = 0; expected < 5; ++expected) {
    uint32_t gaps = 0;
    const A0BandAnalysis::Window result = analyzeTone(tones[expected], gaps);
    uint8_t strongest = 0;
    for (uint8_t band = 1; band < A0BandAnalysis::bandCount; ++band) {
      if (result.rms[band] > result.rms[strongest]) strongest = band;
      assert(isfinite(result.rms[band]));
    }
    assert(strongest == expected);
    assert(gaps == 0);
  }

  // A missing sample must be surfaced as a discontinuity, not interpolated.
  A0BandAnalysis discontinuity;
  for (uint32_t i = 0; i < 512; ++i) {
    const uint32_t sequence = i < 256 ? i + 1U : i + 2U;
    discontinuity.process(2048, sequence, i * 250U, window);
  }
  assert(discontinuity.sequenceGaps() == 1U);
  puts("A0 band-analysis host checks: PASS");
  return 0;
}
