#pragma once

#include <FastLED.h>

#include "runtime/app.h"
#include "../../../Simon_Says_Final_Package/Codex/SimonAudioData.h"

class SimonSaysApp final : public App {
 public:
  void begin(AppContext& context) override;
  void update(AppContext& context) override;
  void stop(AppContext& context) override;
  bool attractScreenActive() const;

 private:
  enum class State : uint8_t {
    Attract,
    LevelIndicator,
    Countdown,
    Demo,
    PlayerReady,
    PlayerInput,
    FinalNoteGrace,
    LevelClear,
    SetClear,
    LifeLost,
    GameOver,
    ScoreSummary,
    GrandVictory,
  };

  static constexpr uint8_t maximumTraditionalLevel = 10;
  static constexpr uint8_t maximumLevel = 20;
  static constexpr uint8_t maximumLives = 5;
  static constexpr uint8_t maximumMelodySteps = 35;
  static constexpr uint32_t levelIndicatorMs = 1800;
  static constexpr uint32_t levelIndicatorFillMs = 1200;
  static constexpr uint32_t countdownMs = 900;
  static constexpr uint32_t playerReadyMs = 400;
  static constexpr uint32_t summaryMs = 1200;
  static constexpr uint32_t finalNoteGraceMs = 750;
  static constexpr uint32_t lifeLostMs = 700;
  static constexpr uint32_t levelClearMs = 550;
  static constexpr uint32_t audioStartupLatencyMs = 0;
  static constexpr uint32_t cheatCodeWindowMs = 1500;
  // A lost pip is permanently retired for the current game, so automatic
  // recovery is disabled to prevent any previously-off location returning.
  static constexpr bool recoverLifeOnSetClear = false;

  void enterState(AppContext& context, State state);
  void resetGameSession();
  bool updateCheatCode(AppContext& context);
  void startNewGame(AppContext& context, uint8_t startingLevel = 1);
  void startLevel(AppContext& context);
  bool startAudio(AppContext& context, uint16_t fileId);
  void clearPanelAndButtonLeds(AppContext& context);
  void updateButtonLeds(AppContext& context);
  bool allButtonsReleased(const AppContext& context) const;
  int8_t freshButton(const AppContext& context) const;
  bool chooseMelodyForLevel(uint8_t level);
  uint16_t introIntervalMs() const;
  uint32_t demoElapsed(const AppContext& context) const;
  uint8_t currentDemoButton(uint32_t elapsed) const;
  uint32_t currentDemoGate(uint32_t elapsed) const;
  void updateDemo(AppContext& context);
  void updatePlayerInput(AppContext& context);
  void acceptPlayerButton(AppContext& context, uint8_t button);
  void startWrongAnswer(AppContext& context);
  void completeCurrentLevel(AppContext& context);
  void finishSetClear(AppContext& context);

  void render(AppContext& context);
  void renderAttract(AppContext& context);
  void renderLevelIndicator(AppContext& context);
  void renderCountdown(AppContext& context);
  void renderDemo(AppContext& context);
  void renderPlayerInput(AppContext& context);
  void renderLevelClear(AppContext& context);
  void renderSetClear(AppContext& context);
  void renderLifeLost(AppContext& context);
  void renderGameOver(AppContext& context);
  void renderGrandVictory(AppContext& context);
  void renderButtonMotif(AppContext& context, uint8_t button,
                         float progress);
  void renderBarRange(LedPanel& panel, uint8_t bar, int16_t first,
                      int16_t last, const CRGB& color);
  void renderHud(LedPanel& panel, uint8_t level, uint8_t count,
                 uint8_t lifeMask, uint8_t earnedBrightness,
                 uint8_t futureBrightness, uint8_t lifeBrightness);
  void renderTierMarker(LedPanel& panel, uint8_t level, uint8_t count,
                        uint8_t earnedBrightness, uint8_t futureBrightness);
  void clearBar(LedPanel& panel, uint8_t bar);
  void setSimonButtonLed(AppContext& context, int8_t button, bool on);

  static CRGB levelColor(uint8_t level);
  static CRGB buttonColor(uint8_t button);
  static uint16_t clampRow(int16_t row);
  static uint8_t clampByte(int16_t value);
  static bool before(uint32_t now, uint32_t deadline);

  State state_ = State::Attract;
  uint32_t stateStartedMs_ = 0;
  uint32_t audioEpochMs_ = 0;
  uint32_t finalNoteUntilMs_ = 0;
  uint32_t playerVisualUntilMs_ = 0;
  uint8_t playerVisualButton_ = 0;
  bool inputArmed_ = false;
  bool gameStarted_ = false;
  uint8_t lives_ = maximumLives;
  uint8_t lostLifePipIndex_ = 2;
  uint8_t lifeMask_ = 0x1F;

  uint8_t level_ = 1;
  uint8_t completedLevel_ = 0;
  uint8_t traditionalSequence_[maximumTraditionalLevel] = {};
  uint8_t playerCursor_ = 0;

  const SimonAudio::Melody* melody_ = nullptr;
  uint32_t usedMelodiesMask_ = 0;
  uint8_t demoCueIndex_ = 0;
  int8_t activeDemoButton_ = -1;
  uint32_t activeDemoStartedMs_ = 0;
  uint32_t activeDemoGateMs_ = 0;
  uint32_t demoGapUntilMs_ = 0;
  uint32_t playerVisualStartedMs_ = 0;
  uint8_t finalNoteButton_ = 0;
  uint16_t finalNoteSample_ = 0;
  bool announcementAttempted_ = false;
  uint8_t cheatStep_ = 0;
  uint8_t cheatCode_ = 0;
  uint32_t cheatDeadlineMs_ = 0;
};
