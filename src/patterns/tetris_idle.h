#pragma once

#include <FastLED.h>

#include "led/led_panel.h"

// Silent, self-playing App 3 home screen. The board is deliberately small and
// fixed-size so it can run indefinitely without heap allocation.
class TetrisIdleScreen final {
 public:
  static constexpr uint8_t boardWidth = 5;
  static constexpr uint8_t boardHeight = 15;
  static constexpr uint8_t cellHeight = 4;

  void begin(LedPanel& panel, uint32_t nowMs);
  void update(LedPanel& panel, uint32_t nowMs);
  void stop(LedPanel& panel);

  struct Shape {
    uint8_t type;
    uint8_t width;
    uint8_t height;
    int8_t cells[4][2];
  };

 private:
  enum class Phase : uint8_t {
    Falling,
    LockHighlight,
    RowFlash,
    Pause,
    Fade,
  };

  static constexpr uint8_t shapeCount = 11;
  static constexpr uint8_t paletteCount = 8;
  static constexpr uint16_t lockHighlightMs = 100;
  static constexpr uint16_t rowFlashMs = 160;
  static constexpr uint16_t fadeMs = 350;
  static constexpr uint16_t minimumFallMs = 140;
  static constexpr uint16_t maximumFallMs = 200;
  static constexpr uint16_t minimumPauseMs = 150;
  static constexpr uint16_t maximumPauseMs = 300;

  static const Shape& shapeAt(uint8_t index);
  static const CRGB& paletteAt(uint8_t index);
  static CRGB scaled(CRGB color, uint8_t scale);

  uint32_t nextRandom();
  uint8_t randomByte(uint8_t limit);
  bool canPlace(const Shape& shape, int8_t x, int8_t y) const;
  int8_t landingY(const Shape& shape, int8_t x) const;
  int32_t scoreCandidate(const Shape& shape, int8_t x, int8_t y,
                         uint16_t& completedRows);
  bool chooseSpawn(uint8_t& shapeIndex, int8_t& x, int8_t& y);
  void spawnPiece(uint32_t nowMs);
  void lockPiece(uint32_t nowMs);
  void compactRows();
  void clearBoard();
  void render(LedPanel& panel, uint32_t nowMs) const;
  void renderCell(LedPanel& panel, uint8_t x, int8_t y,
                  const CRGB& color) const;

  uint8_t board_[boardHeight][boardWidth] = {};
  uint8_t simulationBoard_[boardHeight][boardWidth] = {};
  uint8_t activeShapeIndex_ = 0;
  int8_t activeX_ = 0;
  int8_t activeY_ = 0;
  uint8_t activeColor_ = 1;
  Shape lastShape_ = {};
  int8_t lastX_ = 0;
  int8_t lastY_ = 0;
  uint8_t lastColor_ = 1;
  uint16_t completedRows_ = 0;
  Phase phase_ = Phase::Pause;
  uint32_t phaseStartedMs_ = 0;
  uint32_t nextStepMs_ = 0;
  uint16_t fallIntervalMs_ = minimumFallMs;
  uint16_t pauseIntervalMs_ = minimumPauseMs;
  uint32_t randomState_ = 0x74357435UL;
};
