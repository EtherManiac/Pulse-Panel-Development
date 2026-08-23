#include "playlists/hardware_check_playlist.h"
#include "patterns/blink_pattern.h"

const VisualPlaylist& hardwareCheckPlaylist() {
  static BlinkPattern whiteBlink(CRGB::White, 500, 500);
  static PlaylistEntry entries[] = {durationStep(&whiteBlink, 0)};
  static const PlaylistTrack tracks[] = {{entries, 1}};
  static const VisualPlaylist playlist = {tracks, 1};
  return playlist;
}
