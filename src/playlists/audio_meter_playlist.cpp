#include "playlists/audio_meter_playlist.h"
#include "config/pin_config.h"
#include "patterns/audio_level_meter_pattern.h"

const VisualPlaylist& audioMeterPlaylist() {
  static AudioLevelMeterPattern meter(Pins::audioAnalysisInput);
  static const PlaylistEntry entries[] = {durationStep(&meter, 0)};
  static const PlaylistTrack tracks[] = {{entries, 1}};
  static const VisualPlaylist playlist = {tracks, 1};
  return playlist;
}
