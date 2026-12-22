#pragma once
#include <Arduino.h>

namespace Pins {
constexpr uint8_t ledData = 9;
// Standard Adafruit Music Maker Shield control signals.
constexpr uint8_t mp3CommandSelect = 7;
constexpr uint8_t mp3DataSelect = 6;
constexpr uint8_t sdCardSelect = 4;
constexpr uint8_t mp3DataRequest = 3;
// RESET is carried by the 2x3 ICSP cable and does not need a GPIO assignment.
constexpr int8_t mp3Reset = -1;
// Event, Previous, Pause/Play, and Next use Arduino INPUT_PULLUP pins. Mode is
// read through VS1053 GPIO4 and is configured by the button input module.
constexpr uint8_t arduinoButtons[4] = {2, A3, A4, A5};
constexpr uint8_t musicMakerModeButton = 4;
// Event, Previous, Pause/Play, Next, and Mode indicator LEDs.
constexpr uint8_t buttonLeds[5] = {5, 0, 8, 1, 10};
constexpr int8_t volumeSlider = A1;
constexpr int8_t widebandAudioInput = A2;
constexpr int8_t audioAnalysisInput = A0;
}  // namespace Pins
