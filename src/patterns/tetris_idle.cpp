#include "patterns/tetris_idle.h"

#include <Arduino.h>

namespace {
constexpr TetrisIdleScreen::Shape shapes[] = {
    // I
    {0, 4, 1, {{0, 0}, {1, 0}, {2, 0}, {3, 0}}},
    {0, 1, 4, {{0, 0}, {0, 1}, {0, 2}, {0, 3}}},
    // O
    {1, 2, 2, {{0, 0}, {1, 0}, {0, 1}, {1, 1}}},
    // L
    {2, 2, 3, {{0, 0}, {0, 1}, {0, 2}, {1, 0}}},
    {2, 3, 2, {{0, 0}, {1, 0}, {2, 0}, {2, 1}}},
    {2, 2, 3, {{1, 2}, {1, 1}, {1, 0}, {0, 2}}},
    {2, 3, 2, {{0, 0}, {0, 1}, {1, 1}, {2, 1}}},
    // T
    {3, 3, 2, {{0, 1}, {1, 1}, {2, 1}, {1, 0}}},
    {3, 2, 3, {{0, 2}, {0, 1}, {0, 0}, {1, 1}}},
    {3, 3, 2, {{1, 1}, {0, 0}, {1, 0}, {2, 0}}},
    {3, 2, 3, {{0, 1}, {1, 2}, {1, 1}, {1, 0}}},
};

constexpr CRGB palette[] = {
    CRGB(0, 220, 255),    // cyan
    CRGB(255, 220, 0),    // yellow
    CRGB(255, 100, 0),    // orange
    CRGB(255, 0, 170),    // magenta
    CRGB(30, 230, 70),    // green
    CRGB(30, 90, 255),    // blue
    CRGB(255, 25, 35),    // red
    CRGB(170, 40, 255),   // purple
};

constexpr uint8_t shapeCount = sizeof(shapes) / sizeof(shapes[0]);
constexpr uint8_t paletteCount = sizeof(palette) / sizeof(palette[0]);
}  // namespace

const TetrisIdleScreen::Shape& TetrisIdleScreen::shapeAt(uint8_t index) {
  return shapes[index < shapeCount ? index : 0];
}

const CRGB& TetrisIdleScreen::paletteAt(uint8_t index) {
  return palette[index < paletteCount ? index : 0];
}

CRGB TetrisIdleScreen::scaled(CRGB color, uint8_t scale) {
  color.nscale8_video(scale);
  return color;
}

uint32_t TetrisIdleScreen::nextRandom() {
  uint32_t value = randomState_;
  value ^= value << 13;
  value ^= value >> 17;
  value ^= value << 5;
  randomState_ = value == 0 ? 0x74357435UL : value;
  return randomState_;
}

uint8_t TetrisIdleScreen::randomByte(uint8_t limit) {
  return limit == 0 ? 0 : static_cast<uint8_t>(nextRandom() % limit);
}

bool TetrisIdleScreen::canPlace(const Shape& shape, int8_t x, int8_t y) const {
  for (uint8_t cell = 0; cell < 4; ++cell) {
    const int8_t cellX = x + shape.cells[cell][0];
    const int8_t cellY = y + shape.cells[cell][1];
    if (cellX < 0 || cellX >= static_cast<int8_t>(boardWidth) || cellY < 0) {
      return false;
    }
    // A piece may enter from above the visible board.
    if (cellY >= static_cast<int8_t>(boardHeight)) continue;
    if (board_[cellY][cellX] != 0) return false;
  }
  return true;
}

int8_t TetrisIdleScreen::landingY(const Shape& shape, int8_t x) const {
  int8_t y = static_cast<int8_t>(boardHeight - shape.height);
  while (canPlace(shape, x, static_cast<int8_t>(y - 1))) --y;
  return y;
}

int32_t TetrisIdleScreen::scoreCandidate(const Shape& shape, int8_t x,
                                         int8_t y,
                                         uint16_t& completedRows) {
  for (uint8_t row = 0; row < boardHeight; ++row) {
    for (uint8_t column = 0; column < boardWidth; ++column) {
      simulationBoard_[row][column] = board_[row][column];
    }
  }

  for (uint8_t cell = 0; cell < 4; ++cell) {
    const int8_t cellX = x + shape.cells[cell][0];
    const int8_t cellY = y + shape.cells[cell][1];
    if (cellY >= 0 && cellY < static_cast<int8_t>(boardHeight)) {
      simulationBoard_[cellY][cellX] = 1;
    }
  }

  completedRows = 0;
  for (uint8_t row = 0; row < boardHeight; ++row) {
    bool full = true;
    for (uint8_t column = 0; column < boardWidth; ++column) {
      if (simulationBoard_[row][column] == 0) {
        full = false;
        break;
      }
    }
    if (full) completedRows |= static_cast<uint16_t>(1U << row);
  }

  if (completedRows != 0) {
    uint8_t writeRow = 0;
    for (uint8_t readRow = 0; readRow < boardHeight; ++readRow) {
      if (completedRows & static_cast<uint16_t>(1U << readRow)) continue;
      if (writeRow != readRow) {
        for (uint8_t column = 0; column < boardWidth; ++column) {
          simulationBoard_[writeRow][column] = simulationBoard_[readRow][column];
        }
      }
      ++writeRow;
    }
    while (writeRow < boardHeight) {
      for (uint8_t column = 0; column < boardWidth; ++column) {
        simulationBoard_[writeRow][column] = 0;
      }
      ++writeRow;
    }
  }

  uint8_t heights[boardWidth] = {};
  uint8_t maxHeight = 0;
  uint8_t holes = 0;
  for (uint8_t column = 0; column < boardWidth; ++column) {
    bool seenBlock = false;
    for (int8_t row = boardHeight - 1; row >= 0; --row) {
      if (simulationBoard_[row][column] != 0) {
        if (!seenBlock) {
          heights[column] = static_cast<uint8_t>(row + 1);
          if (heights[column] > maxHeight) maxHeight = heights[column];
          seenBlock = true;
        }
      } else if (seenBlock) {
        ++holes;
      }
    }
  }

  uint8_t bumpiness = 0;
  for (uint8_t column = 1; column < boardWidth; ++column) {
    bumpiness = static_cast<uint8_t>(bumpiness +
        abs(static_cast<int16_t>(heights[column]) - heights[column - 1]));
  }

  return -static_cast<int32_t>(completedRows != 0 ?
                                   __builtin_popcount(completedRows) * 1000
                                                   : 0) +
         static_cast<int32_t>(holes) * 80L +
         static_cast<int32_t>(maxHeight) * 5L +
         static_cast<int32_t>(bumpiness) * 10L;
}

bool TetrisIdleScreen::chooseSpawn(uint8_t& shapeIndex, int8_t& x,
                                   int8_t& y) {
  const uint8_t selectedType = randomByte(4);
  bool found = false;
  int32_t bestScore = 0;
  uint8_t similarCount = 0;

  for (uint8_t index = 0; index < shapeCount; ++index) {
    const Shape& shape = shapeAt(index);
    if (shape.type != selectedType) continue;
    for (int8_t column = 0;
         column <= static_cast<int8_t>(boardWidth - shape.width); ++column) {
      const int8_t spawnY = static_cast<int8_t>(boardHeight - shape.height);
      if (!canPlace(shape, column, spawnY)) continue;
      const int8_t candidateY = landingY(shape, column);
      if (candidateY >= static_cast<int8_t>(boardHeight)) continue;
      uint16_t completedRows = 0;
      const int32_t score = scoreCandidate(shape, column, candidateY,
                                           completedRows);
      if (!found || score < bestScore - 12) {
        found = true;
        bestScore = score;
        shapeIndex = index;
        x = column;
        y = candidateY;
        similarCount = 1;
      } else if (score <= bestScore + 12) {
        ++similarCount;
        if (randomByte(similarCount) == 0) {
          shapeIndex = index;
          x = column;
          y = candidateY;
        }
      }
    }
  }
  return found;
}

void TetrisIdleScreen::clearBoard() {
  for (uint8_t row = 0; row < boardHeight; ++row) {
    for (uint8_t column = 0; column < boardWidth; ++column) {
      board_[row][column] = 0;
    }
  }
}

void TetrisIdleScreen::begin(LedPanel& panel, uint32_t nowMs) {
  clearBoard();
  randomState_ ^= nowMs * 2654435761UL;
  phaseStartedMs_ = nowMs;
  phase_ = Phase::Pause;
  pauseIntervalMs_ = 0;
  spawnPiece(nowMs);
  render(panel, nowMs);
}

void TetrisIdleScreen::stop(LedPanel& panel) {
  clearBoard();
  phase_ = Phase::Pause;
  completedRows_ = 0;
  panel.clear();
}

void TetrisIdleScreen::spawnPiece(uint32_t nowMs) {
  uint8_t shapeIndex = 0;
  int8_t spawnX = 0;
  int8_t spawnY = 0;
  if (!chooseSpawn(shapeIndex, spawnX, spawnY)) {
    phase_ = Phase::Fade;
    phaseStartedMs_ = nowMs;
    completedRows_ = 0;
    return;
  }

  activeShapeIndex_ = shapeIndex;
  activeX_ = spawnX;
  activeY_ = static_cast<int8_t>(boardHeight - shapeAt(shapeIndex).height);
  activeColor_ = static_cast<uint8_t>(1U + randomByte(paletteCount));
  fallIntervalMs_ = static_cast<uint16_t>(
      minimumFallMs + randomByte(maximumFallMs - minimumFallMs + 1U));
  phase_ = Phase::Falling;
  phaseStartedMs_ = nowMs;
  nextStepMs_ = nowMs + fallIntervalMs_;
}

void TetrisIdleScreen::lockPiece(uint32_t nowMs) {
  const Shape& shape = shapeAt(activeShapeIndex_);
  lastShape_ = shape;
  lastX_ = activeX_;
  lastY_ = activeY_;
  lastColor_ = activeColor_;
  for (uint8_t cell = 0; cell < 4; ++cell) {
    const int8_t x = activeX_ + shape.cells[cell][0];
    const int8_t y = activeY_ + shape.cells[cell][1];
    if (x >= 0 && x < static_cast<int8_t>(boardWidth) &&
        y >= 0 && y < static_cast<int8_t>(boardHeight)) {
      board_[y][x] = activeColor_;
    }
  }

  completedRows_ = 0;
  for (uint8_t row = 0; row < boardHeight; ++row) {
    bool full = true;
    for (uint8_t column = 0; column < boardWidth; ++column) {
      if (board_[row][column] == 0) {
        full = false;
        break;
      }
    }
    if (full) completedRows_ |= static_cast<uint16_t>(1U << row);
  }
  phase_ = Phase::LockHighlight;
  phaseStartedMs_ = nowMs;
}

void TetrisIdleScreen::compactRows() {
  if (completedRows_ == 0) return;
  uint8_t writeRow = 0;
  for (uint8_t readRow = 0; readRow < boardHeight; ++readRow) {
    if (completedRows_ & static_cast<uint16_t>(1U << readRow)) continue;
    if (writeRow != readRow) {
      for (uint8_t column = 0; column < boardWidth; ++column) {
        board_[writeRow][column] = board_[readRow][column];
      }
    }
    ++writeRow;
  }
  while (writeRow < boardHeight) {
    for (uint8_t column = 0; column < boardWidth; ++column) {
      board_[writeRow][column] = 0;
    }
    ++writeRow;
  }
  completedRows_ = 0;
}

void TetrisIdleScreen::update(LedPanel& panel, uint32_t nowMs) {
  switch (phase_) {
    case Phase::Falling:
      if (static_cast<int32_t>(nowMs - nextStepMs_) >= 0) {
        const Shape& shape = shapeAt(activeShapeIndex_);
        if (canPlace(shape, activeX_, static_cast<int8_t>(activeY_ - 1))) {
          --activeY_;
          nextStepMs_ = nowMs + fallIntervalMs_;
        } else {
          lockPiece(nowMs);
        }
      }
      break;
    case Phase::LockHighlight:
      if (nowMs - phaseStartedMs_ >= lockHighlightMs) {
        if (completedRows_ != 0) {
          phase_ = Phase::RowFlash;
          phaseStartedMs_ = nowMs;
        } else {
          phase_ = Phase::Pause;
          phaseStartedMs_ = nowMs;
          pauseIntervalMs_ = static_cast<uint16_t>(
              minimumPauseMs + randomByte(maximumPauseMs - minimumPauseMs + 1U));
        }
      }
      break;
    case Phase::RowFlash:
      if (nowMs - phaseStartedMs_ >= rowFlashMs) {
        compactRows();
        phase_ = Phase::Pause;
        phaseStartedMs_ = nowMs;
        pauseIntervalMs_ = static_cast<uint16_t>(
            minimumPauseMs + randomByte(maximumPauseMs - minimumPauseMs + 1U));
      }
      break;
    case Phase::Pause:
      if (nowMs - phaseStartedMs_ >= pauseIntervalMs_) {
        spawnPiece(nowMs);
      }
      break;
    case Phase::Fade:
      if (nowMs - phaseStartedMs_ >= fadeMs) {
        clearBoard();
        spawnPiece(nowMs);
      }
      break;
  }
  render(panel, nowMs);
}

void TetrisIdleScreen::renderCell(LedPanel& panel, uint8_t x, int8_t y,
                                  const CRGB& color) const {
  if (x >= boardWidth || y < 0 || y >= static_cast<int8_t>(boardHeight)) return;
  const uint16_t first = static_cast<uint16_t>(y) * cellHeight;
  for (uint8_t offset = 0; offset < cellHeight; ++offset) {
    panel.setBarPixel(x, first + offset, color);
  }
}

void TetrisIdleScreen::render(LedPanel& panel, uint32_t nowMs) const {
  panel.clear();
  uint8_t fadeScale = 255;
  if (phase_ == Phase::Fade) {
    const uint32_t elapsed = nowMs - phaseStartedMs_;
    fadeScale = elapsed >= fadeMs
                    ? 0
                    : static_cast<uint8_t>((fadeMs - elapsed) * 255U / fadeMs);
  }

  for (uint8_t row = 0; row < boardHeight; ++row) {
    for (uint8_t column = 0; column < boardWidth; ++column) {
      const uint8_t value = board_[row][column];
      if (value == 0) continue;
      CRGB color = scaled(paletteAt(value - 1), 166);
      if (completedRows_ & static_cast<uint16_t>(1U << row)) {
        color = CRGB::White;
      }
      color.nscale8_video(fadeScale);
      renderCell(panel, column, row, color);
    }
  }

  if (phase_ == Phase::Falling) {
    const Shape& shape = shapeAt(activeShapeIndex_);
    CRGB color = scaled(paletteAt(activeColor_ - 1), fadeScale);
    for (uint8_t cell = 0; cell < 4; ++cell) {
      renderCell(panel, static_cast<uint8_t>(activeX_ + shape.cells[cell][0]),
                 activeY_ + shape.cells[cell][1], color);
    }
  } else if (phase_ == Phase::LockHighlight) {
    CRGB color = scaled(paletteAt(lastColor_ - 1), fadeScale);
    const Shape& shape = lastShape_;
    for (uint8_t cell = 0; cell < 4; ++cell) {
      renderCell(panel, static_cast<uint8_t>(lastX_ + shape.cells[cell][0]),
                 lastY_ + shape.cells[cell][1], color);
    }
  }
}
