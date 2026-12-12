#pragma once

#include "apps/pattern_preview/new_music_patterns.h"
#include "audio/shuffled_track_player.h"
#include "patterns/legacy_bar_mix_pattern.h"
#include "patterns/overlay_event_pattern.h"
#include "patterns/fireworks_event.h"
#include "patterns/triggered_pulse_pattern.h"
#include "playlists/playlist_player.h"
#include "runtime/app.h"
#include "apps/simon_says/simon_says_app.h"

// App 1: audio-level/equalizer-style display plus Event overlay.
class EqualizerEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  PlaylistPlayer visuals_;
  ShuffledTrackPlayer tracks_;
  OverlayEventPattern overlayEvents_;
  OverlayEventPatternSelector overlaySelector_;
};

// App 2: the complete visual pattern playlist plus Event overlay.
class PlaylistEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  static constexpr uint32_t patternDurationMs = 18000;
  static constexpr uint8_t maximumVisualWeight = 20;
  static constexpr uint8_t playlistVisualCount = newMusicPatternCount + 1;

  void beginVisualPattern(AppContext& context, uint8_t index);
  void resetVisualSelection();
  uint8_t chooseNextVisualPattern();

  NewMusicPattern visuals_;
  LegacyBarMixPattern legacyVisual_;
  ShuffledTrackPlayer tracks_;
  OverlayEventPattern overlayEvents_;
  OverlayEventPatternSelector overlaySelector_;
  uint8_t visualPatternIndex_ = 0;
  uint8_t visualPickWeights_[playlistVisualCount] = {};
  uint32_t visualPatternStartedMs_ = 0;
};

// App 3: audio-synchronized Fireworks Show 9005. The former 20 standalone
// visual events remain archived in patterns/event_pattern.*.
class EventOnlyApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  FireworksEvent fireworks_;
};

// App 4: Guitar Hero. This is the terminal mode in the app cycle, but it still
// uses all five physical buttons as gameplay inputs. A sustained Mode + Event
// hold returns to App 1.
class GuitarHeroApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  static constexpr uint8_t gameplayButtonCount = 5;
  static constexpr uint16_t targetRowPosition = 5;
  static constexpr uint32_t targetRowDelayMs = 1000;
  static constexpr uint32_t targetLightStepMs = 75;
  static constexpr uint32_t targetRowSequenceMs = 375;

  TriggeredPulsePattern pulses_{900, 3, 200, true, 100, true};
  uint32_t startupSequenceStartedMs_ = 0;
  bool audioHardwareReady_ = false;
  bool introTrackFinished_ = false;
  bool mainPlaybackStarted_ = false;
};
