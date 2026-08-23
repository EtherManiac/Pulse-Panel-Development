#include <Arduino.h>
#include "system/full_system.h"
namespace { FullSystem systemRunner; }
void setup() { systemRunner.begin(); }
void loop() { systemRunner.update(); }
