#pragma once
#include <Arduino.h>

namespace Pins {
constexpr uint8_t ledData = 6;
// VS1053 breakout connections recovered from Speaker_demo.ino.
constexpr uint8_t mp3CommandSelect = 2;
constexpr uint8_t mp3DataSelect = 3;
constexpr uint8_t sdCardSelect = 4;
constexpr uint8_t mp3DataRequest = 5;
constexpr uint8_t mp3Reset = 8;
// Reserved until the final control hardware and wiring are chosen.
constexpr int8_t buttons[5] = {-1, -1, -1, -1, -1};
constexpr int8_t volumeSlider = -1;
constexpr int8_t powerSwitch = -1;
constexpr int8_t audioAnalysisInput = A0;
}  // namespace Pins
