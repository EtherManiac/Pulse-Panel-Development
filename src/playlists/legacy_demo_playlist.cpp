#include "playlists/legacy_demo_playlist.h"
#include "patterns/alternating_colors_pattern.h"
#include "patterns/moving_light_pattern.h"
#include "patterns/solid_color_pattern.h"

const VisualPlaylist& legacyDemoPlaylist() {
  // Bit masks preserve the original grouping: outer 0/4, inner 1/3, center 2.
  constexpr uint8_t outerBars = (1U << 0) | (1U << 4);
  constexpr uint8_t innerBars = (1U << 1) | (1U << 3);
  constexpr uint8_t centerBar = (1U << 2);

  static MovingLightPattern outerMoving(CRGB::Blue, 1200, 700, 3, 4, 160,
                                        false, false, outerBars);
  static AlternatingColorsPattern outerAlternating(CRGB::Green, CRGB(140, 0, 255),
                                                    250, outerBars);
  static SolidColorPattern innerRed(CRGB::Red, innerBars);
  static SolidColorPattern innerWhite(CRGB(180, 180, 180), innerBars);
  static SolidColorPattern centerWhite(CRGB(180, 180, 180), centerBar);
  static SolidColorPattern centerRed(CRGB::Red, centerBar);

  static const PlaylistEntry outerEntries[] = {
      durationStep(&outerMoving, 10000), durationStep(&outerAlternating, 10000)};
  static const PlaylistEntry innerEntries[] = {
      durationStep(&innerRed, 6000), durationStep(&innerWhite, 6000)};
  static const PlaylistEntry centerEntries[] = {
      durationStep(&centerWhite, 6000), durationStep(&centerRed, 6000)};
  static const PlaylistTrack tracks[] = {
      {outerEntries, 2}, {innerEntries, 2}, {centerEntries, 2}};
  static const VisualPlaylist playlist = {tracks, 3};
  return playlist;
}
