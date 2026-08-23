#pragma once
#include "led/led_panel.h"
#include "types/visual_context.h"

class Pattern {
 public:
  virtual ~Pattern() = default;
  virtual void begin(LedPanel& panel, const VisualContext& context) = 0;
  // Returns true when one complete pattern cycle finishes. Playlist tracks use
  // this for the legacy cycle-count stop condition.
  virtual bool update(LedPanel& panel, const VisualContext& context) = 0;
};
