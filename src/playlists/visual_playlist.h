#pragma once
#include <Arduino.h>
#include "patterns/pattern.h"

enum class PlaylistStopMode : uint8_t { Duration, CycleCount };

struct PlaylistEntry {
  Pattern* pattern;
  PlaylistStopMode stopMode;
  uint32_t durationMs;
  uint16_t cycleCount;
};

constexpr PlaylistEntry durationStep(Pattern* pattern, uint32_t durationMs) {
  return {pattern, PlaylistStopMode::Duration, durationMs, 0};
}

constexpr PlaylistEntry cycleStep(Pattern* pattern, uint16_t cycleCount) {
  return {pattern, PlaylistStopMode::CycleCount, 0, cycleCount};
}
struct PlaylistTrack { const PlaylistEntry* entries; uint8_t entryCount; };
struct VisualPlaylist { const PlaylistTrack* tracks; uint8_t trackCount; };
