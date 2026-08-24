#pragma once
#include <Arduino.h>

namespace AudioConfig {
// VS1053 values are attenuation in 0.5 dB steps: 36 is -18 dB, approximately
// 40% of the signal amplitude produced by the previous value of 20 (-10 dB).
constexpr uint8_t startupVolumeLeft = 36;
constexpr uint8_t startupVolumeRight = 36;
// Four-digit names match the SD card scheme in the old speaker demo.
constexpr char hardwareTestTrack[] = "0001.mp3";
constexpr uint16_t trackCount = 25;
constexpr uint16_t maximumSupportedTracks = 300;
}  // namespace AudioConfig
