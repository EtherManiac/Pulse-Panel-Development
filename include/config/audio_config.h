#pragma once
#include <Arduino.h>

namespace AudioConfig {
constexpr uint8_t startupVolumeLeft = 20;
constexpr uint8_t startupVolumeRight = 20;
// Four-digit names match the SD card scheme in the old speaker demo.
constexpr char hardwareTestTrack[] = "0001.mp3";
constexpr uint16_t trackCount = 25;
constexpr uint16_t maximumSupportedTracks = 300;
}  // namespace AudioConfig
