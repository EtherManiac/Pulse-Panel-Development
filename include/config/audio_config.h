#pragma once
#include <Arduino.h>

namespace AudioConfig {
// VS1053 values are attenuation in 0.5 dB steps: 36 is -18 dB, approximately
// 40% of the signal amplitude produced by the previous value of 20 (-10 dB).
constexpr uint8_t startupVolumeLeft = 36;
constexpr uint8_t startupVolumeRight = 36;
// The VS1053 volume setting is attenuation in 0.5 dB steps. The A1 slider
// maps from quiet (-40 dB) at 0 V to maximum output at 5 V.
constexpr uint16_t volumeSliderAdcMax = 1023;
constexpr uint8_t volumeSliderMinAttenuation = 80;
constexpr uint8_t volumeSliderMaxAttenuation = 0;
// SD-card filename policy:
//   0000-1000: user music/audio
//   9000-9999: system cues, tests, and app startup audio
// Playback keeps the established 0001 starting point; 0000 remains inside
// the reserved user range but is not part of the current shuffled sequence.
constexpr uint16_t userTrackFirst = 1;
constexpr uint16_t userTrackLast = 1000;
constexpr uint16_t systemTrackFirst = 9000;
constexpr uint16_t systemTrackLast = 9999;

// Guitar Hero startup cue played while the five lights appear.
constexpr char guitarHeroIntroTrack[] = "9000.mp3";
// App 4 full-song allocations. 0016.mp3 remains available on the SD card;
// the user copies it to 8700.mp3 for the migrated App 4 catalog.
constexpr char guitarHeroTakeMeOutTrack[] = "8700.mp3";
constexpr char guitarHeroFreeBirdTrack[] = "8701.mp3";
constexpr char guitarHeroConfirmTrack[] = "8500.mp3";
constexpr char guitarHeroFailureTrack[] = "8501.mp3";
constexpr char guitarHeroVictoryTrack[] = "8502.mp3";
constexpr char guitarHeroRatingTrack[] = "8503.mp3";
constexpr char guitarHeroTakeMeOutPreviewTrack[] = "8600.mp3";
constexpr char guitarHeroFreeBirdPreviewTrack[] = "8601.mp3";
constexpr char fireworksEventTrack[] = "9005.mp3";
// App 3 Event Only allocation: 7000-7049.
constexpr char eventRandomizeOnCue[] = "7000.mp3";
constexpr char eventRandomizeOffCue[] = "7001.mp3";
constexpr char fireworksAnnouncementCue[] = "7010.mp3";
constexpr char thunderstormAnnouncementCue[] = "7011.mp3";
constexpr char thunderstormEventTrack[] = "7031.mp3";
constexpr char blackHoleAnnouncementCue[] = "7012.mp3";
constexpr char blackHoleEventTrack[] = "7032.mp3";
constexpr char supernovaAnnouncementCue[] = "7013.mp3";
constexpr char supernovaEventTrack[] = "7033.mp3";
constexpr char jackpotAnnouncementCue[] = "7015.mp3";
constexpr char jackpotEventTrack[] = "7035.mp3";
constexpr char glitchAnnouncementCue[] = "7018.mp3";
constexpr char glitchEventTrack[] = "7038.mp3";
constexpr char pinballAnnouncementCue[] = "7020.mp3";
constexpr char pinballEventTrack[] = "7040.mp3";  // 10.520 s reference edit
constexpr char rippleAnnouncementCue[] = "7021.mp3";
constexpr char rippleSamples[][9] = {
    "7041.mp3", "7042.mp3", "7043.mp3", "7044.mp3", "7045.mp3"};
// Soundtrack-only offsets in VS1053 attenuation units (negative boosts).
constexpr int8_t blackHoleVolumeOffsetUnits = 0;
constexpr int8_t supernovaVolumeOffsetUnits = 0;
constexpr int8_t jackpotVolumeOffsetUnits = 0;
constexpr int8_t glitchVolumeOffsetUnits = 0;
constexpr int8_t pinballVolumeOffsetUnits = -12;  // +6 dB
constexpr int8_t rippleVolumeOffsetUnits = 0;
// VS1053 attenuation units are 0.5 dB each. This is a +6 dB soundtrack-only
// boost for Thunderstorm, represented as -12 attenuation units.
constexpr int8_t thunderstormVolumeBoostDb = 6;
constexpr int8_t thunderstormVolumeOffsetUnits = -12;
constexpr uint16_t simonSaysEntryTrackId = 9006;
constexpr uint16_t simonSaysLifeLostTrackId = 8003;
// Hidden App 4 calibration metronome. The corresponding 9007.mp3 must be
// supplied on the SD card; it is never part of the normal music shuffle.
constexpr uint16_t guitarHeroCalibrationTrackId = 9007;
constexpr char bandDiagnosticTrack[] = "9008.mp3";
constexpr uint8_t bandDiagnosticAttenuation = 12;  // VS1053 half-dB steps
constexpr char pulseIgnitionTrack[] = "9009.mp3";  // Power-on/reset only.
// 9001-9004 are the menu/page transition sounds, one per app.
constexpr char equalizerModeCue[] = "9001.mp3";
constexpr char playlistModeCue[] = "9002.mp3";
constexpr char eventOnlyModeCue[] = "9003.mp3";
constexpr char guitarHeroModeCue[] = "9004.mp3";
// Keep the standalone hardware test in the system range without colliding
// with the four menu sounds or the Guitar Hero startup cue.
constexpr char hardwareTestTrack[] = "9999.mp3";
constexpr uint16_t previousTrackWindowSeconds = 5;
// Number of populated user tracks currently expected by the shuffled player.
constexpr uint16_t trackCount = 25;
constexpr uint16_t maximumSupportedTracks = 300;
}  // namespace AudioConfig
