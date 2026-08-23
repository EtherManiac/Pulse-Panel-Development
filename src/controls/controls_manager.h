#pragma once
#include "types/control_state.h"

// Placeholder facade for controls that do not have final hardware yet.
class ControlsManager {
 public:
  void begin();
  void update();
  const ControlState& state() const;
 private:
  ControlState state_;
};
