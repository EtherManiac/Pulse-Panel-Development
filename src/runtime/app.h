#pragma once

#include "runtime/app_context.h"

// A runtime app owns behavior, but not the shared hardware. App instances are
// statically allocated and are entered/exited cooperatively by AppManager.
class App {
 public:
  virtual ~App() = default;
  virtual void begin(AppContext& context) = 0;
  virtual void update(AppContext& context) = 0;
  virtual void stop(AppContext& context) = 0;
};
