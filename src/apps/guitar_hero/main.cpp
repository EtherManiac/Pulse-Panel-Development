#include <Arduino.h>
#include "audio/audio_player.h"
#include "audio/shuffled_track_player.h"
#include "button_leds/button_led_bank.h"
#include "config/audio_config.h"
#include "config/pin_config.h"
#include "controls/button_inputs.h"
#include "led/led_panel.h"
#include "patterns/triggered_pulse_pattern.h"
#include "runtime/serial_stop_monitor.h"

namespace {
AudioPlayer audio;
ShuffledTrackPlayer shuffledTracks;
ButtonInputs buttons;
ButtonLedBank buttonLeds;
LedPanel panel;
// Notes spawn at the far end and travel down toward logical position zero.
// Notes cross the bar in 0.9 seconds. While held, the moving head leaves its
// tail pinned at the top; release detaches the tail without capping note length.
TriggeredPulsePattern pulses(900, 3, 200, true, 100, true);
SerialStopMonitor stopMonitor;
AudioState audioState;
ControlState controlState;
uint32_t startupSequenceStartedMs = 0;
bool audioHardwareReady = false;
bool introTrackFinished = false;
bool mainPlaybackStarted = false;

constexpr ControlButton allButtons[] = {
    ControlButton::Event,
    ControlButton::Previous,
    ControlButton::PausePlay,
    ControlButton::Next,
    ControlButton::Mode,
};

constexpr CRGB buttonColors[] = {
    CRGB::White,
    CRGB::Red,
    CRGB::Yellow,
    CRGB::Green,
    CRGB::Blue,
};

// Logical position zero is the bottom on every bar, regardless of serpentine
// physical wiring. Position five is therefore the sixth LED from the bottom.
constexpr uint16_t targetRowPosition = 5;

// 0017 is the one-time startup cue. This temporary switch keeps 0016 as the
// main looping track; set it false to return to shuffled playback afterward.
constexpr char introTrack[] = "0017.mp3";
constexpr bool forceMainTrack0016 = true;
constexpr char forcedMainTrack[] = "0016.mp3";

constexpr uint32_t targetRowDelayMs = 1000;
constexpr uint32_t targetLightStepMs = 75;
constexpr uint32_t targetRowSequenceMs = 375;

ButtonLed correspondingLed(ControlButton button) {
  switch (button) {
    case ControlButton::Event: return ButtonLed::Event;
    case ControlButton::Previous: return ButtonLed::Previous;
    case ControlButton::PausePlay: return ButtonLed::PausePlay;
    case ControlButton::Next: return ButtonLed::Next;
    case ControlButton::Mode: return ButtonLed::Mode;
  }
  return ButtonLed::Event;
}

void stopApp() {
  audio.stop();
  buttonLeds.clear();
  panel.clear();
  panel.show();
}
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(200);
  stopMonitor.begin();
  panel.begin();
  buttonLeds.begin();
  randomSeed(analogRead(Pins::audioAnalysisInput) ^ micros());

  audioHardwareReady = audio.begin();
  Serial.println(audioHardwareReady ? F("Audio hardware ready")
                                    : F("Audio hardware unavailable"));
  buttons.begin(audio);
  if (audioHardwareReady) {
    Serial.println(F("Playing startup track: 0017.mp3"));
    if (!audio.play(introTrack)) {
      Serial.println(F("Could not start 0017.mp3"));
      introTrackFinished = true;
    }
  } else {
    introTrackFinished = true;
  }
  startupSequenceStartedMs = millis();

  const VisualContext context{millis(), audioState, controlState};
  pulses.begin(panel, context);
  panel.showIfDirty();
  Serial.println(F("Guitar Hero startup sequence running."));
}

void loop() {
  if (stopMonitor.update()) stopApp();
  if (stopMonitor.isStopped()) return;

  const uint32_t nowMs = millis();
  audio.update();
  const uint32_t startupElapsedMs = nowMs - startupSequenceStartedMs;
  const bool startupComplete =
      startupElapsedMs >= targetRowDelayMs + targetRowSequenceMs;

  if (audioHardwareReady && !introTrackFinished && !audio.isPlaying()) {
    introTrackFinished = true;
    Serial.println(F("Startup track complete"));
  }
  if (audioHardwareReady && introTrackFinished && startupComplete) {
    if (!mainPlaybackStarted) {
      if (forceMainTrack0016) {
        Serial.println(F("Starting main track: 0016.mp3"));
        mainPlaybackStarted = audio.play(forcedMainTrack);
      } else {
        mainPlaybackStarted =
            shuffledTracks.begin(audio, AudioConfig::trackCount);
      }
    } else if (forceMainTrack0016) {
      if (!audio.isPlaying()) audio.play(forcedMainTrack);
    } else {
      shuffledTracks.update();
    }
  }
  audioState.trackPlaying = audio.isPlaying();

  if (!startupComplete) {
    if (startupElapsedMs >= targetRowDelayMs) {
      const uint8_t litTargets = min<uint8_t>(
          LedConfig::barCount,
          1 + (startupElapsedMs - targetRowDelayMs) / targetLightStepMs);
      for (uint8_t bar = 0; bar < litTargets; ++bar) {
        panel.setBarPixel(bar, targetRowPosition, buttonColors[bar]);
      }
      panel.showIfDirty();
    }
    return;
  }

  buttons.update(nowMs);
  for (ControlButton button : allButtons) {
    if (!buttons.changed(button)) continue;
    const bool pressed = buttons.pressed(button);
    buttonLeds.set(correspondingLed(button), pressed);
    const uint8_t bar = static_cast<uint8_t>(button);
    if (pressed) {
      if (!pulses.beginHold(bar, buttonColors[bar], nowMs)) {
        Serial.println(F("Pulse queue full; trigger ignored"));
      }
    } else {
      pulses.endHold(bar, nowMs);
    }
  }

  const VisualContext context{nowMs, audioState, controlState};
  pulses.update(panel, context);
  for (uint8_t bar = 0; bar < LedConfig::barCount; ++bar) {
    panel.setBarPixel(bar, targetRowPosition, buttonColors[bar]);
  }
  panel.showIfDirty();
}
