#include "button_leds/button_led_bank.h"
#include "config/pin_config.h"

void ButtonLedBank::begin() {
  // Establish the active-high OFF level before switching each pin to output to
  // avoid a visible startup flash.
  for (uint8_t index = 0; index < ledCount; ++index) {
    digitalWrite(Pins::buttonLeds[index], LOW);
    pinMode(Pins::buttonLeds[index], OUTPUT);
  }
  mask_ = 0;
  suppressed_ = false;
  initialized_ = true;
}

void ButtonLedBank::clear() { setMask(0); }

void ButtonLedBank::set(ButtonLed led, bool on) {
  const uint8_t bit = 1U << static_cast<uint8_t>(led);
  setMask(on ? static_cast<uint8_t>(mask_ | bit)
             : static_cast<uint8_t>(mask_ & ~bit));
}

void ButtonLedBank::setMask(uint8_t mask) {
  mask &= allLedsMask;
  if (suppressed_) mask = 0;
  if (!initialized_ || mask == mask_) return;
  const uint8_t changed = mask ^ mask_;
  for (uint8_t index = 0; index < ledCount; ++index) {
    const uint8_t bit = 1U << index;
    if (changed & bit) {
      digitalWrite(Pins::buttonLeds[index], mask & bit ? HIGH : LOW);
    }
  }
  mask_ = mask;
}

void ButtonLedBank::setSuppressed(bool suppressed) {
  suppressed_ = suppressed;
  if (suppressed_) setMask(0);
}

bool ButtonLedBank::suppressed() const { return suppressed_; }

uint8_t ButtonLedBank::mask() const { return mask_; }
