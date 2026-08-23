#pragma once
#include <Arduino.h>
struct ControlState {
  bool buttons[5] = {false, false, false, false, false};
  uint8_t volume = 20;
  bool powerEnabled = true;
};
