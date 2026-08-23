#pragma once
#include "playlists/visual_playlist.h"

class PlaylistPlayer {
 public:
  void begin(const VisualPlaylist& playlist, LedPanel& panel, const VisualContext& context);
  void update(LedPanel& panel, const VisualContext& context);
 private:
  static constexpr uint8_t maximumTracks = 5;
  struct TrackState {
    uint8_t currentEntry = 0;
    uint32_t entryStartedMs = 0;
    uint16_t completedCycles = 0;
  };
  const VisualPlaylist* playlist_ = nullptr;
  TrackState trackStates_[maximumTracks];
};
