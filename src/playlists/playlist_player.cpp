#include "playlists/playlist_player.h"

void PlaylistPlayer::begin(const VisualPlaylist& playlist, LedPanel& panel,
                           const VisualContext& context) {
  playlist_ = &playlist;
  const uint8_t trackCount = min(playlist.trackCount, maximumTracks);
  for (uint8_t track = 0; track < trackCount; ++track) {
    trackStates_[track].currentEntry = 0;
    trackStates_[track].entryStartedMs = context.nowMs;
    trackStates_[track].completedCycles = 0;
    if (playlist.tracks[track].entryCount > 0) {
      playlist.tracks[track].entries[0].pattern->begin(panel, context);
    }
  }
  panel.showIfDirty();
}
void PlaylistPlayer::update(LedPanel& panel, const VisualContext& context) {
  if (playlist_ == nullptr) return;
  const uint8_t trackCount = min(playlist_->trackCount, maximumTracks);
  for (uint8_t track = 0; track < trackCount; ++track) {
    const PlaylistTrack& definition = playlist_->tracks[track];
    if (definition.entryCount == 0) continue;
    TrackState& state = trackStates_[track];
    const PlaylistEntry& entry = definition.entries[state.currentEntry];
    if (entry.pattern->update(panel, context)) ++state.completedCycles;

    const bool durationComplete = entry.stopMode == PlaylistStopMode::Duration &&
        entry.durationMs != 0 && context.nowMs - state.entryStartedMs >= entry.durationMs;
    const bool cyclesComplete = entry.stopMode == PlaylistStopMode::CycleCount &&
        state.completedCycles >= entry.cycleCount;
    if (!durationComplete && !cyclesComplete) continue;

    state.currentEntry = (state.currentEntry + 1) % definition.entryCount;
    state.entryStartedMs = context.nowMs;
    state.completedCycles = 0;
    definition.entries[state.currentEntry].pattern->begin(panel, context);
  }
  panel.showIfDirty();
}
