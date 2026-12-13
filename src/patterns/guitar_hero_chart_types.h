#pragma once

#include <stdint.h>

// Common layout shared by the read-only App 4 chart sources. Keeping the
// chart element type identical lets the runtime select a chart by pointer
// without copying either song into RAM or casting between incompatible types.
struct GuitarHeroChartNote {
  uint32_t hitTimeMs;
  uint16_t holdMs;
  uint8_t lane;
};

struct GuitarHeroChartPhrase {
  uint16_t firstIndex;
  uint16_t lastIndexInclusive;
};
