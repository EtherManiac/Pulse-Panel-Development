// c++ -std=c++17 -Itests/app3_host -Isrc tests/launch_disco_host.cpp src/patterns/launch_disco_events.cpp -o shows
// ./shows reference/Rocket_Launch.rgb reference/Disco.rgb
// The reference files are supplied separately in App3_Rocket_and_Disco_Codex.zip.
#include "patterns/launch_disco_events.h"

#include <stdio.h>
#include <stdlib.h>

static void check(const char* path, bool (*render)(LedPanel&, uint32_t), int duration) {
  FILE* file = fopen(path, "rb");
  assert(file);
  LedPanel panel;
  uint8_t expected[900];
  static_assert(sizeof panel.pixels == sizeof expected);
  int differences = 0;
  for (int ms = 0; ms < duration; ++ms) {
    const bool complete = render(panel, ms);
    assert(!complete);
    if (ms == 0 || ms >= 12780) assert(panel.dark());
    if (ms % 25) continue;
    const auto bytes = fread(expected, 1, sizeof expected, file);
    assert(bytes == sizeof expected);
    const auto* actual = reinterpret_cast<const uint8_t*>(panel.pixels);
    for (unsigned i = 0; i < sizeof expected; ++i) {
      const int delta = abs(int(actual[i]) - expected[i]);
      if (delta > 1) {
        fprintf(stderr, "%s at %d ms, lane %u, row %u, channel %u: %u vs %u\n",
                path, ms, i / 180, i / 3 % 60, i % 3, actual[i], expected[i]);
        abort();
      }
      differences += delta;
    }
  }
  assert(fgetc(file) == EOF);
  fclose(file);
  const bool complete = render(panel, duration);
  assert(complete && panel.dark());
  render(panel, 6500);
  assert(!panel.dark());
  render(panel, 0);
  assert(panel.dark());
  printf("%s passed %d frames with %d one-step differences\n", path, duration / 25, differences);
}

int main(int argc, char** argv) {
  assert(argc == 3);
  check(argv[1], LaunchDiscoEvents::rocketLaunch, 12000);
  check(argv[2], LaunchDiscoEvents::discoParty, 13000);
}
