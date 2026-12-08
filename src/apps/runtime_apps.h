#pragma once

#include "audio/shuffled_track_player.h"
#include "patterns/triggered_pulse_pattern.h"
#include "playlists/playlist_player.h"
#include "runtime/app.h"

// App 1: audio-level/equalizer-style display plus Event overlay.
class EqualizerEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  PlaylistPlayer visuals_;
  ShuffledTrackPlayer tracks_;
};

// App 2: the existing animated playlist plus Event overlay.
class PlaylistEventApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;

 private:
  PlaylistPlayer visuals_;
  ShuffledTrackPlayer tracks_;
};

// App 3: intentionally small hook for the future Event-only behavior.
class EventOnlyApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;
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
