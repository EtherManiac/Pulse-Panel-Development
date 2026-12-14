#include "playlists/audio_meter_playlist.h"
#include "config/pin_config.h"
#include "patterns/audio_level_meter_pattern.h"

const VisualPlaylist& audioMeterPlaylist() {
  static const PlaylistEntry entries[] = {durationStep(&audioMeterPattern(), 0)};
  static const PlaylistTrack tracks[] = {{entries, 1}};
  static const VisualPlaylist playlist = {tracks, 1};
  return playlist;
}

AudioLevelMeterPattern& audioMeterPattern() {
  static AudioLevelMeterPattern meter(Pins::audioAnalysisInput);
  return meter;
}
