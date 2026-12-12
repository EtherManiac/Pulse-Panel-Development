#include "apps/simon_says/simon_says_app.h"

#include <Arduino.h>
#include <math.h>

#include "config/led_config.h"

namespace {
constexpr CRGB white = CRGB(255, 255, 255);
constexpr CRGB black = CRGB(0, 0, 0);
constexpr CRGB mintWhite = CRGB(200, 255, 218);
constexpr CRGB gold = CRGB(255, 187, 53);
constexpr CRGB paleGold = CRGB(255, 218, 128);
constexpr CRGB warmWhite = CRGB(255, 233, 197);

constexpr uint8_t buttonLedIndex(uint8_t button) { return button; }

CRGB scaleColor(const CRGB& color, uint8_t amount) {
  return CRGB(
      static_cast<uint8_t>((static_cast<uint16_t>(color.r) * amount + 127U) /
                           255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.g) * amount + 127U) /
                           255U),
      static_cast<uint8_t>((static_cast<uint16_t>(color.b) * amount + 127U) /
                           255U));
}

CRGB blendColor(const CRGB& first, const CRGB& second, uint8_t amount) {
  return CRGB(
      static_cast<uint8_t>(first.r +
                           (static_cast<int16_t>(second.r) - first.r) *
                               amount / 255),
      static_cast<uint8_t>(first.g +
                           (static_cast<int16_t>(second.g) - first.g) *
                               amount / 255),
      static_cast<uint8_t>(first.b +
                           (static_cast<int16_t>(second.b) - first.b) *
                               amount / 255));
}

bool elapsedAtLeast(uint32_t now, uint32_t start, uint32_t duration) {
  return now - start >= duration;
}
}  // namespace

void SimonSaysApp::begin(AppContext& context) {
  context.audio.stop();
  level_ = 1;
  completedLevel_ = 0;
  playerCursor_ = 0;
  usedMelodiesMask_ = 0;
  melody_ = nullptr;
  gameStarted_ = false;
  inputArmed_ = false;
  context.buttonLeds.clear();
  enterState(context, State::Attract);
  Serial.println(F("Simon Says App 5 ready"));
}

void SimonSaysApp::stop(AppContext& context) {
  context.audio.stop();
  melody_ = nullptr;
  gameStarted_ = false;
  context.buttonLeds.clear();
  context.panel.clear();
  context.panel.showIfDirty();
}

void SimonSaysApp::update(AppContext& context) {
  switch (state_) {
    case State::Attract: {
      const int8_t pressed = freshButton(context);
      if (pressed >= 0 && !gameStarted_) startNewGame(context);
      break;
    }
    case State::LevelIndicator:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_, levelIndicatorMs)) {
        enterState(context, State::Countdown);
      }
      break;
    case State::Countdown:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_, countdownMs)) {
        enterState(context, State::Demo);
      }
      break;
    case State::Demo:
      updateDemo(context);
      break;
    case State::PlayerReady:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_, playerReadyMs) &&
          allButtonsReleased(context)) {
        inputArmed_ = true;
        enterState(context, State::PlayerInput);
      }
      break;
    case State::PlayerInput:
      updatePlayerInput(context);
      break;
    case State::FinalNoteGrace:
      if (!before(context.nowMs, finalNoteUntilMs_)) {
        if (level_ >= maximumLevel) {
          completedLevel_ = maximumLevel;
          enterState(context, State::GrandVictory);
        } else {
          completedLevel_ = level_;
          ++level_;
          startLevel(context);
        }
      }
      break;
    case State::RoundSuccess:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_,
                         SimonAudio::levelBeatDurationMs)) {
        if (level_ >= maximumLevel) {
          completedLevel_ = maximumLevel;
          enterState(context, State::GrandVictory);
        } else {
          completedLevel_ = level_;
          ++level_;
          startLevel(context);
        }
      }
      break;
    case State::GameOver:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_,
                         SimonAudio::gameOverDurationMs)) {
        enterState(context, State::ScoreSummary);
      }
      break;
    case State::ScoreSummary:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_, summaryMs)) {
        context.audio.stop();
        gameStarted_ = false;
        enterState(context, State::Attract);
      }
      break;
    case State::GrandVictory:
      if (elapsedAtLeast(context.nowMs, stateStartedMs_,
                         SimonAudio::grandFinaleDurationMs)) {
        context.audio.stop();
        gameStarted_ = false;
        enterState(context, State::Attract);
      }
      break;
  }

  updateButtonLeds(context);
  render(context);
}

void SimonSaysApp::enterState(AppContext& context, State state) {
  state_ = state;
  stateStartedMs_ = context.nowMs;
  playerVisualUntilMs_ = 0;
  demoGapUntilMs_ = 0;
  activeDemoButton_ = -1;
  activeDemoStartedMs_ = 0;
  activeDemoGateMs_ = 0;
  demoCueIndex_ = 0;
  inputArmed_ = false;
  context.buttonLeds.clear();

  if (state == State::Attract) {
    context.audio.stop();
    gameStarted_ = false;
  } else if (state == State::Demo) {
    audioEpochMs_ = context.nowMs + audioStartupLatencyMs;
    if (melody_ != nullptr) startAudio(context, melody_->demoId);
  } else if (state == State::RoundSuccess) {
    audioEpochMs_ = context.nowMs + audioStartupLatencyMs;
    startAudio(context, SimonAudio::levelBeatId);
  } else if (state == State::GameOver) {
    audioEpochMs_ = context.nowMs + audioStartupLatencyMs;
    startAudio(context, SimonAudio::gameOverId);
  } else if (state == State::GrandVictory) {
    audioEpochMs_ = context.nowMs + audioStartupLatencyMs;
    startAudio(context, SimonAudio::grandFinaleId);
  }
}

void SimonSaysApp::startNewGame(AppContext& context) {
  context.audio.stop();
  level_ = 1;
  completedLevel_ = 0;
  playerCursor_ = 0;
  usedMelodiesMask_ = 0;
  melody_ = nullptr;
  traditionalSequence_[0] = static_cast<uint8_t>(random(5));
  gameStarted_ = true;
  Serial.println(F("Simon Says: new game"));
  startLevel(context);
}

void SimonSaysApp::startLevel(AppContext& context) {
  playerCursor_ = 0;
  if (level_ <= maximumTraditionalLevel) {
    if (level_ > 1) {
      traditionalSequence_[level_ - 1] = static_cast<uint8_t>(random(5));
    }
    melody_ = nullptr;
  } else {
    if (!chooseMelodyForLevel(level_)) {
      Serial.println(F("Simon Says: melody pool exhausted"));
      enterState(context, State::GameOver);
      return;
    }
  }
  Serial.print(F("Simon Says level "));
  Serial.println(level_);
  enterState(context, State::LevelIndicator);
}

void SimonSaysApp::startAudio(AppContext& context, uint16_t fileId) {
  char filename[13];
  snprintf(filename, sizeof(filename), "%04u.mp3",
           static_cast<unsigned>(fileId));
  if (!context.audio.play(filename)) {
    Serial.print(F("Simon Says audio unavailable: "));
    Serial.println(filename);
  }
}

void SimonSaysApp::clearPanelAndButtonLeds(AppContext& context) {
  context.panel.clear();
  context.buttonLeds.clear();
}

void SimonSaysApp::updateButtonLeds(AppContext& context) {
  context.buttonLeds.clear();
  if (state_ == State::Demo && activeDemoButton_ >= 0 &&
      !before(context.nowMs, demoGapUntilMs_)) {
    setSimonButtonLed(context, activeDemoButton_, true);
  } else if ((state_ == State::PlayerInput || state_ == State::FinalNoteGrace) &&
             playerVisualButton_ < 5 &&
             context.buttons.pressed(static_cast<ControlButton>(
                 playerVisualButton_))) {
    setSimonButtonLed(context, playerVisualButton_, true);
  }
}

bool SimonSaysApp::allButtonsReleased(const AppContext& context) const {
  for (uint8_t button = 0; button < 5; ++button) {
    if (context.buttons.pressed(static_cast<ControlButton>(button))) return false;
  }
  return true;
}

int8_t SimonSaysApp::freshButton(const AppContext& context) const {
  int8_t result = -1;
  for (uint8_t button = 0; button < 5; ++button) {
    const ControlButton control = static_cast<ControlButton>(button);
    if (!context.buttons.changed(control) || !context.buttons.pressed(control)) {
      continue;
    }
    if (result >= 0) return -2;
    result = static_cast<int8_t>(button);
  }
  return result;
}

bool SimonSaysApp::chooseMelodyForLevel(uint8_t level) {
  uint8_t first = 0;
  uint8_t last = 4;
  if (level >= 13 && level <= 15) {
    first = 5;
    last = 9;
  } else if (level >= 16 && level <= 18) {
    first = 10;
    last = 14;
  } else if (level >= 19) {
    first = 15;
    last = 19;
  }

  uint8_t available[5] = {};
  uint8_t count = 0;
  for (uint8_t index = first; index <= last; ++index) {
    if (!(usedMelodiesMask_ & (1UL << index))) available[count++] = index;
  }
  if (count == 0) return false;

  const uint8_t selected = available[random(count)];
  usedMelodiesMask_ |= 1UL << selected;
  melody_ = &SimonAudio::melodies[selected];
  Serial.print(F("Simon Says melody demo "));
  Serial.println(melody_->demoId);
  return true;
}

uint16_t SimonSaysApp::introIntervalMs() const {
  if (level_ <= 1) return 650;
  if (level_ >= 10) return 350;
  return static_cast<uint16_t>(650U -
      (300UL * (level_ - 1U)) / 9U);
}

uint32_t SimonSaysApp::demoElapsed(const AppContext& context) const {
  if (before(context.nowMs, audioEpochMs_)) return 0;
  return context.nowMs - audioEpochMs_;
}

uint8_t SimonSaysApp::currentDemoButton(uint32_t elapsed) const {
  if (level_ <= maximumTraditionalLevel) {
    const uint16_t interval = introIntervalMs();
    const uint8_t index = static_cast<uint8_t>(elapsed / interval);
    return index < level_ ? traditionalSequence_[index] : 255;
  }
  if (melody_ == nullptr) return 255;
  uint8_t selected = 255;
  for (uint8_t index = 0; index < melody_->count; ++index) {
    if (elapsed >= melody_->steps[index].onsetMs) selected =
        static_cast<uint8_t>(melody_->steps[index].button - 1U);
    else break;
  }
  return selected;
}

uint32_t SimonSaysApp::currentDemoGate(uint32_t elapsed) const {
  if (level_ <= maximumTraditionalLevel) {
    const uint16_t interval = introIntervalMs();
    const uint8_t index = static_cast<uint8_t>(elapsed / interval);
    return index < level_ ? 220U : 0U;
  }
  if (melody_ == nullptr) return 0;
  uint32_t onset = 0;
  uint32_t gate = 0;
  for (uint8_t index = 0; index < melody_->count; ++index) {
    if (elapsed >= melody_->steps[index].onsetMs) {
      onset = melody_->steps[index].onsetMs;
      gate = melody_->steps[index].gateMs;
    } else break;
  }
  return elapsed >= onset ? gate : 0;
}

void SimonSaysApp::updateDemo(AppContext& context) {
  const uint32_t elapsed = demoElapsed(context);
  const uint8_t count = level_ <= maximumTraditionalLevel
      ? level_ : (melody_ == nullptr ? 0 : melody_->count);

  uint32_t totalDuration = 0;
  if (level_ <= maximumTraditionalLevel) {
    totalDuration = static_cast<uint32_t>(count) * introIntervalMs() + 250U;
  } else if (melody_ != nullptr) {
    totalDuration = melody_->durationMs;
  }

  while (demoCueIndex_ < count) {
    const uint32_t onset = level_ <= maximumTraditionalLevel
        ? static_cast<uint32_t>(demoCueIndex_) * introIntervalMs()
        : melody_->steps[demoCueIndex_].onsetMs;
    if (elapsed < onset) break;

    const int8_t previousButton = activeDemoButton_;
    activeDemoButton_ = static_cast<int8_t>(currentDemoButton(onset));
    activeDemoStartedMs_ = audioEpochMs_ + onset;
    activeDemoGateMs_ = level_ <= maximumTraditionalLevel
        ? 220U : melody_->steps[demoCueIndex_].gateMs;
    if (previousButton == activeDemoButton_) {
      demoGapUntilMs_ = activeDemoStartedMs_ + 25U;
    }
    if (level_ <= maximumTraditionalLevel) {
      startAudio(context, SimonAudio::introSampleIds[activeDemoButton_]);
    }
    ++demoCueIndex_;
  }

  if (elapsed >= totalDuration) {
    context.audio.stop();
    enterState(context, State::PlayerReady);
  }
}

void SimonSaysApp::updatePlayerInput(AppContext& context) {
  if (!inputArmed_) {
    if (!allButtonsReleased(context)) return;
    inputArmed_ = true;
  }

  const int8_t pressed = freshButton(context);
  if (pressed == -2) {
    startWrongAnswer(context);
  } else if (pressed >= 0) {
    acceptPlayerButton(context, static_cast<uint8_t>(pressed));
  }
}

void SimonSaysApp::acceptPlayerButton(AppContext& context, uint8_t button) {
  uint8_t expected = 255;
  uint16_t sampleId = 0;
  uint16_t gateMs = 220;
  if (level_ <= maximumTraditionalLevel) {
    if (playerCursor_ < level_) expected = traditionalSequence_[playerCursor_];
    if (expected < 5) sampleId = SimonAudio::introSampleIds[expected];
  } else if (melody_ != nullptr && playerCursor_ < melody_->count) {
    const SimonAudio::Step& step = melody_->steps[playerCursor_];
    expected = static_cast<uint8_t>(step.button - 1U);
    sampleId = step.sampleId;
    gateMs = step.gateMs;
  }

  if (button != expected || sampleId == 0) {
    startWrongAnswer(context);
    return;
  }

  startAudio(context, sampleId);
  playerVisualButton_ = button;
  playerVisualStartedMs_ = context.nowMs;
  playerVisualUntilMs_ = context.nowMs +
      min<uint32_t>(650U, max<uint32_t>(100U, gateMs));
  ++playerCursor_;
  const uint8_t required = level_ <= maximumTraditionalLevel
      ? level_ : (melody_ == nullptr ? 0 : melody_->count);
  if (playerCursor_ >= required) {
    finalNoteUntilMs_ = context.nowMs +
        min<uint32_t>(finalNoteGraceMs, max<uint32_t>(100U, gateMs));
    enterState(context, State::FinalNoteGrace);
  }
}

void SimonSaysApp::startWrongAnswer(AppContext& context) {
  Serial.println(F("Simon Says: incorrect answer"));
  enterState(context, State::GameOver);
}

void SimonSaysApp::render(AppContext& context) {
  context.panel.clear();
  switch (state_) {
    case State::Attract: renderAttract(context); break;
    case State::LevelIndicator: renderLevelIndicator(context); break;
    case State::Countdown: renderCountdown(context); break;
    case State::Demo: renderDemo(context); break;
    case State::PlayerReady: break;
    case State::PlayerInput: renderPlayerInput(context); break;
    case State::FinalNoteGrace: renderPlayerInput(context); break;
    case State::RoundSuccess: renderLevelBeat(context); break;
    case State::GameOver: renderGameOver(context); break;
    case State::ScoreSummary:
      renderTierMarker(context.panel, completedLevel_, completedLevel_,
                       levelColor(completedLevel_));
      break;
    case State::GrandVictory: renderGrandVictory(context); break;
  }
  context.panel.showIfDirty();
}

void SimonSaysApp::renderAttract(AppContext& context) {
  const float elapsed = static_cast<float>(context.nowMs - stateStartedMs_);
  for (uint8_t button = 0; button < 5; ++button) {
    const float phase = elapsed / 3000.0f + button * 0.175f;
    const int16_t center = static_cast<int16_t>(
        29.5f + 17.0f * sinf(phase * 6.2831853f));
    for (int16_t offset = -5; offset <= 5; ++offset) {
      const uint8_t distance = static_cast<uint8_t>(abs(offset));
      const uint8_t brightness = static_cast<uint8_t>(
          distance >= 5 ? 15U : 180U - distance * 32U);
      context.panel.setBarPixel(button, clampRow(center + offset),
                                 scaleColor(buttonColor(button), brightness));
    }
  }
}

void SimonSaysApp::renderLevelIndicator(AppContext& context) {
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  const uint8_t count = elapsed < 400U
      ? static_cast<uint8_t>((static_cast<uint32_t>(level_) * elapsed) / 400U)
      : level_;
  renderTierMarker(context.panel, level_, count, levelColor(level_));
}

void SimonSaysApp::renderCountdown(AppContext& context) {
  const uint8_t stage = min<uint8_t>(2, (context.nowMs - stateStartedMs_) / 300U);
  const int16_t first = 23;
  const int16_t last = 36;
  if (stage == 0) {
    renderBarRange(context.panel, 1, first, last, white);
    renderBarRange(context.panel, 2, first, last, white);
    renderBarRange(context.panel, 3, first, last, white);
  } else if (stage == 1) {
    renderBarRange(context.panel, 1, first, last, white);
    renderBarRange(context.panel, 3, first, last, white);
  } else {
    renderBarRange(context.panel, 2, first, last, white);
  }
}

void SimonSaysApp::renderDemo(AppContext& context) {
  if (activeDemoButton_ < 0 || activeDemoButton_ >= 5 ||
      before(context.nowMs, demoGapUntilMs_)) return;
  const uint32_t elapsed = context.nowMs - activeDemoStartedMs_;
  if (elapsed >= activeDemoGateMs_) return;
  const float progress = activeDemoGateMs_ == 0 ? 0.0f :
      min<float>(1.0f, static_cast<float>(elapsed) / activeDemoGateMs_);
  renderButtonMotif(context, static_cast<uint8_t>(activeDemoButton_), progress);
}

void SimonSaysApp::renderPlayerInput(AppContext& context) {
  if (context.nowMs >= playerVisualUntilMs_) return;
  const uint32_t duration = playerVisualUntilMs_ - playerVisualStartedMs_;
  const float progress = duration == 0 ? 1.0f : min<float>(
      1.0f, static_cast<float>(context.nowMs - playerVisualStartedMs_) /
            duration);
  renderButtonMotif(context, playerVisualButton_, progress);
}

void SimonSaysApp::renderLevelBeat(AppContext& context) {
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  uint8_t rows = 0;
  CRGB color = CRGB(48, 255, 112);
  if (elapsed >= 420U) {
    rows = 60;
    color = mintWhite;
  } else if (elapsed >= 270U) {
    rows = 45;
  } else if (elapsed >= 135U) {
    rows = 30;
  } else {
    rows = 15;
  }
  for (uint8_t bar = 0; bar < 5; ++bar) {
    renderBarRange(context.panel, bar, 0, rows - 1, color);
  }
}

void SimonSaysApp::renderGameOver(AppContext& context) {
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  uint8_t rows = 60;
  if (elapsed >= 830U) rows = elapsed >= 1680U ? 0 : 4;
  else if (elapsed >= 510U) rows = 20;
  else if (elapsed >= 250U) rows = 40;
  for (uint8_t bar = 0; bar < 5; ++bar) {
    renderBarRange(context.panel, bar, 0, rows - 1,
                   scaleColor(CRGB(255, 48, 48),
                              elapsed >= 830U ?
                                  static_cast<uint8_t>(255U -
                                      ((elapsed - 830U) * 255U) / 850U) : 255U));
  }
}

void SimonSaysApp::renderGrandVictory(AppContext& context) {
  const uint32_t elapsed = context.nowMs - stateStartedMs_;
  if (elapsed < 1818U) {
    const float progress = elapsed / 1818.0f;
    constexpr uint8_t heights[5] = {35, 48, 60, 48, 35};
    for (uint8_t bar = 0; bar < 5; ++bar) {
      renderBarRange(context.panel, bar, 0,
                     static_cast<int16_t>(heights[bar] * progress), gold);
    }
  } else if (elapsed < 3636U) {
    const uint8_t pulse = static_cast<uint8_t>(
        90U + 90U * sinf((elapsed - 1818U) / 260.0f));
    for (uint8_t bar = 0; bar < 5; ++bar) {
      renderBarRange(context.panel, bar, 12, 47, scaleColor(gold, pulse));
      renderBarRange(context.panel, bar, 25, 34, paleGold);
    }
  } else if (elapsed < 5568U) {
    const float progress = (elapsed - 3636U) / 1932.0f;
    for (uint8_t bar = 0; bar < 5; ++bar) {
      const uint8_t height = static_cast<uint8_t>(
          min<float>(60.0f, 30.0f + 30.0f * progress +
                              (bar == 2 ? 8.0f : 0.0f)));
      renderBarRange(context.panel, bar, 0, height - 1, gold);
      renderBarRange(context.panel, bar, height - 5, height - 1, warmWhite);
    }
  } else if (elapsed < 7045U) {
    const uint32_t phase = (elapsed - 5568U) / 180U;
    for (uint8_t bar = 0; bar < 5; ++bar) {
      const int16_t head = static_cast<int16_t>(
          ((elapsed - 5568U) * 60U) / 1477U) -
          abs(static_cast<int16_t>(bar) - 2) * 4;
      renderBarRange(context.panel, bar, head - 14, head - 4, gold);
      renderBarRange(context.panel, bar, head - 3, head, warmWhite);
      if (((phase + bar) % 3U) == 0) {
        renderBarRange(context.panel, bar, head - 20, head - 18, paleGold);
      }
    }
  } else {
    const uint32_t remaining = SimonAudio::grandFinaleDurationMs - elapsed;
    if (remaining <= 650U) {
      const uint8_t brightness = static_cast<uint8_t>(
          min<uint32_t>(255U, remaining * 255U / 650U));
      for (uint8_t bar = 0; bar < 5; ++bar) {
        for (uint8_t marker = 0; marker < 20; ++marker) {
          context.panel.setBarPixel(bar, 1U + 3U * marker,
                                    scaleColor(gold, brightness));
        }
      }
    } else {
      for (uint8_t bar = 0; bar < 5; ++bar) {
        renderBarRange(context.panel, bar, 0, 59, scaleColor(gold, 120));
        renderBarRange(context.panel, bar, 25, 34, warmWhite);
      }
      for (uint8_t bar = 0; bar < 5; ++bar) {
        for (uint8_t marker = 0; marker < 8; ++marker) {
          const uint32_t hash = static_cast<uint32_t>(bar * 37U + marker * 71U) +
              elapsed / 140U;
          if ((hash % 7U) == 0U) {
            context.panel.setBarPixel(bar, 4U + marker * 7U, paleGold);
          }
        }
      }
    }
  }
}

void SimonSaysApp::renderButtonMotif(AppContext& context, uint8_t button,
                                     float progress) {
  LedPanel& panel = context.panel;
  if (button == 0) {
    const int16_t head = static_cast<int16_t>(12.0f + 35.0f * progress);
    for (int16_t row = head - 18; row <= head + 5; ++row) {
      if (row < 0 || row >= 60) continue;
      const int16_t distance = head - row;
      const CRGB color = distance <= 3 ? white :
          scaleColor(CRGB(255, 48, 48),
                     clampByte(230 - max<int16_t>(0, distance - 4) * 11));
      panel.setBarPixel(button, static_cast<uint16_t>(row), color);
    }
  } else if (button == 1) {
    const int16_t upper = static_cast<int16_t>(12.0f + 14.0f * progress);
    const int16_t lower = static_cast<int16_t>(47.0f - 14.0f * progress);
    for (int16_t center : {upper, lower}) {
      renderBarRange(panel, button, center - 4, center + 4,
                     CRGB(255, 181, 32));
      renderBarRange(panel, button, center - 1, center + 1, white);
    }
  } else if (button == 2) {
    const int16_t radius = static_cast<int16_t>(9.0f + 18.0f * progress);
    for (int16_t row = 30 - radius; row <= 30 + radius; ++row) {
      const uint8_t distance = static_cast<uint8_t>(abs(row - 30));
      const uint8_t brightness = clampByte(220 - distance * 5);
      panel.setBarPixel(button, clampRow(row),
                        distance <= 4 ? white :
                            scaleColor(CRGB(48, 255, 112), brightness));
    }
  } else if (button == 3) {
    const int16_t head = static_cast<int16_t>(47.0f - 35.0f * progress);
    for (int16_t row = head - 4; row <= head + 18; ++row) {
      if (row < 0 || row >= 60) continue;
      const int16_t distance = row - head;
      const CRGB color = distance <= 3 ? white :
          scaleColor(CRGB(48, 165, 255),
                     clampByte(230 - max<int16_t>(0, distance - 4) * 11));
      panel.setBarPixel(button, static_cast<uint16_t>(row), color);
    }
  } else {
    const int16_t width = static_cast<int16_t>(3.0f + 3.0f * progress);
    const int16_t centers[3] = {10, 30, 49};
    for (uint8_t index = 0; index < 3; ++index) {
      renderBarRange(panel, button, centers[index] - width,
                     centers[index] + width, CRGB(176, 96, 255));
      renderBarRange(panel, button, centers[index] - 1,
                     centers[index] + 1, white);
    }
  }
}

void SimonSaysApp::renderBarRange(LedPanel& panel, uint8_t bar, int16_t first,
                                  int16_t last, const CRGB& color) {
  if (first > last || bar >= 5 || last < 0 || first >= 60) return;
  first = max<int16_t>(0, first);
  last = min<int16_t>(59, last);
  for (int16_t row = first; row <= last; ++row) {
    panel.setBarPixel(bar, static_cast<uint16_t>(row), color);
  }
}

void SimonSaysApp::renderTierMarker(LedPanel& panel, uint8_t level,
                                    uint8_t count, const CRGB& color) {
  if (level == 0) return;
  for (uint8_t marker = 0; marker < count; ++marker) {
    panel.setBarPixel(2, 1U + 3U * marker, color);
  }
}

void SimonSaysApp::setSimonButtonLed(AppContext& context, int8_t button,
                                     bool on) {
  if (button < 0 || button >= 5) return;
  context.buttonLeds.set(static_cast<ButtonLed>(buttonLedIndex(button)), on);
}

CRGB SimonSaysApp::levelColor(uint8_t level) {
  if (level <= 10) return white;
  if (level <= 12) return CRGB(57, 255, 101);
  if (level <= 15) return CRGB(54, 184, 255);
  if (level <= 18) return CRGB(255, 176, 32);
  return CRGB(255, 48, 48);
}

CRGB SimonSaysApp::buttonColor(uint8_t button) {
  static constexpr CRGB colors[5] = {
      CRGB(255, 48, 48), CRGB(255, 181, 32), CRGB(48, 255, 112),
      CRGB(48, 165, 255), CRGB(176, 96, 255)};
  return button < 5 ? colors[button] : black;
}

uint16_t SimonSaysApp::clampRow(int16_t row) {
  return row < 0 ? 0 : row >= 60 ? 59 : static_cast<uint16_t>(row);
}

uint8_t SimonSaysApp::clampByte(int16_t value) {
  return value <= 0 ? 0 : value >= 255 ? 255 : static_cast<uint8_t>(value);
}

bool SimonSaysApp::before(uint32_t now, uint32_t deadline) {
  return static_cast<int32_t>(now - deadline) < 0;
}
