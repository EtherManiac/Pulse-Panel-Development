#pragma once

#include "led/led_panel.h"

// Absolute milliseconds from the VS1053 initial buffer fill. Positive offsets
// advance visuals only. Soundtrack offsets are in config/audio_config.h.
namespace ArcadeEvents {
namespace Jackpot {
constexpr int16_t timingOffsetMs = 0;
constexpr uint16_t lockMs[] = {1200, 1700, 2200, 2700, 3200};
constexpr uint16_t burstMs = 3250;
constexpr uint16_t rainbowMs = 3450;
constexpr uint16_t finaleMs = 5920;
constexpr uint16_t durationMs = 7600;
// Gold accents from the chime attacks in 7035, including the fast cascade.
constexpr uint16_t chimeMs[] = {
    3580, 3860, 4150, 4400, 4650, 4725, 4820, 4895, 4980, 5065,
    5150, 5235, 5320, 5405, 5490, 5580, 5660, 5750, 5830};
constexpr uint16_t reelSpeed = 105;  // Rows per second on the first reel.
constexpr uint16_t decelerationMs = 180;
constexpr uint8_t blockHeight = 10;
constexpr uint8_t separator = 2;
constexpr uint8_t winningHeight = 16;
constexpr uint8_t lineBrightness = 225;
constexpr uint8_t bandSpeed = 52;  // Rows per second.
constexpr uint8_t bandThickness = 10;  // Rows per hue band.
constexpr uint8_t finaleBrightness = 230;
}  // namespace Jackpot

namespace Glitch {
constexpr int16_t timingOffsetMs = 0;
constexpr uint16_t crashMs = 6300;
constexpr uint16_t lineMs = 6700;
constexpr uint16_t blackoutMs = 6850;
constexpr uint16_t durationMs = 7200;
constexpr uint16_t criticalMs = 4650;
constexpr uint16_t instabilityMs = 5930;
constexpr uint8_t displacement = 12;  // Rows.
constexpr uint8_t blockSize = 6;
constexpr uint8_t rgbIntensity = 218;
constexpr uint8_t signalLossPercent = 100;
constexpr uint8_t maxCoveragePercent = 92;
constexpr uint16_t crashFlashMs = 100;
constexpr uint8_t crashBrightness = 214;
constexpr uint16_t collapseMs = 300;  // Vertical collapse ends at lineMs.

enum Fault : uint8_t { Shift = 1, Loss = 2, Split = 4, Blocks = 8, Freeze = 16 };
struct Cue {
  uint16_t startMs;
  uint16_t durationMs;
  uint8_t faults;
  uint8_t firstBar;  // Zero based, left to right.
  uint8_t bars;
  uint8_t firstRow;  // Zero at bottom.
  uint8_t rows;
};
constexpr Cue cues[] = {
    // Start, duration, transformations, bar span, row span
    { 720, 110, Shift,                         1, 1, 23, 30},
    {1240, 140, Loss,                          3, 1,  5, 29},
    {1880, 280, Split,                         1, 3, 24, 31},
    {2480, 170, Blocks,                        2, 1, 34,  6},
    {2760, 230, Shift,                         1, 3, 13, 40},
    {3130, 340, Split,                         0, 5,  0, 41},
    {3650, 240, Freeze,                        0, 3,  0, 52},
    {3970, 320, Blocks,                        1, 4, 12, 32},
    {4370, 240, Loss | Shift,                  0, 4,  5, 48},
    {criticalMs, 310, Shift | Split | Blocks,  0, 4,  6, 49},
    {4990, 240, Shift | Blocks,                0, 5,  9, 44},
    {5260, 370, Shift | Split | Blocks | Loss, 0, 5,  4, 52},
    {5660, 240, Split | Loss,                  0, 5,  3, 54},
    {instabilityMs, 370, Shift | Split | Blocks | Loss, 0, 5, 2, 56},
};
}  // namespace Glitch

bool jackpot(LedPanel& panel, uint32_t elapsedMs);
bool glitch(LedPanel& panel, uint32_t elapsedMs);
}  // namespace ArcadeEvents
