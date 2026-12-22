// c++ -std=c++17 -Iinclude tests/eq_beat_grid_host.cpp src/audio/eq_beat_grid.cpp
#include "audio/eq_beat_grid.h"

#include <cassert>
#include <cmath>
#include <cstring>

static void checkTempo(unsigned bpm, bool wide, bool missedBeat) {
  EqBeatGrid grid;
  unsigned ticks = 0;
  // Sample on the 20 ms ADC cadence, including a microsecond wrap.
  const uint32_t start = 0xffc00000;
  int previous = -1;
  for (uint32_t ms = 0; ms < 16000; ms += 20) {
    const int beat = (ms + 10) * bpm / 60000;
    const bool hit = previous != beat && !(missedBeat && beat % 7 == 4);
    previous = beat;
    const bool tick = grid.sample(start + ms * 1000, hit && !wide, hit && wide,
                                  hit ? 0.95f : 0.52f, 0.60f);
    if (ms >= 8000 && tick) ++ticks;
  }
  assert(std::fabs(grid.bpm() - bpm) < 1);
  assert(std::strcmp(grid.source(), wide ? "A2" : "A0") == 0);
  assert(std::fabs(ticks - 8.0f * bpm / 60 * EqBlendConfig::stepsPerBeat) < 2);
  grid.pause();
  assert(grid.level() == 0);
  for (uint32_t ms = 16000; ms < 18500; ms += 20) {
    grid.sample(start + ms * 1000, false, false, 0, 0);
  }
  assert(grid.bpm() == 0 && grid.stepUs() == EqBlendConfig::fallbackStepUs);
}

int main() {
  checkTempo(60, false, false);
  checkTempo(90, true, false);
  checkTempo(112, false, true);
  checkTempo(120, false, false);
  checkTempo(127, true, false);
  checkTempo(180, false, false);

  EqBeatGrid grid;
  // Keep a short peak until the subdivision ends, then release it.
  assert(grid.sample(0, false, false, 0.25f, 0));
  assert(!grid.sample(20000, false, false, 0.95f, 0));
  assert(!grid.sample(40000, false, false, 0.32f, 0));
  assert(grid.level() == 0.25f);
  grid.sample(60000, false, false, 0.32f, 0);
  assert(grid.sample(80000, false, false, 0.32f, 0));
  assert(grid.level() == 0.95f);
  for (uint32_t ms = 100; ms < 12000; ms += 20) {
    grid.sample(ms * 1000, false, false, 0.95f, 0.95f * grid.heightGain());
  }
  assert(std::fabs(grid.heightGain() * 0.95f - EqBlendConfig::targetFill) < 0.02f);
  const float gain = grid.heightGain();
  for (uint32_t ms = 12000; ms < 17000; ms += 20) {
    grid.sample(ms * 1000, false, false, 0, 0);
  }
  assert(grid.heightGain() == gain && grid.level() == 0);
  grid.reset();
  assert(grid.heightGain() == EqBlendConfig::initialHeightGain);
  return 0;
}
