#include <Arduino.h>

namespace {
constexpr int sliderPin = A1;
constexpr int adcBits = 10;  // Match the main firmware's volume mapping.
constexpr int adcMax = (1 << adcBits) - 1;
constexpr int samplesPerReading = 20;

float referenceVolts;
int lowCount = adcMax;
int highCount = 0;

void printReading(int count) {
  Serial.print(count * referenceVolts / adcMax, 3);
  Serial.print(" V (");
  Serial.print(count);
  Serial.print(")");
}
}  // namespace

void setup() {
  Serial.begin(115200);
  analogReadResolution(adcBits);
  // The UNO R4 WiFi core estimates the supply once using its onboard divider.
  referenceVolts = analogReference();
  analogRead(sliderPin);  // Discard the first sample after switching inputs.
}

void loop() {
  while (Serial.available() > 0) {
    const int key = Serial.read();
    if (key == 'r' || key == 'R') {
      lowCount = adcMax;
      highCount = 0;
    }
  }

  // Average before tracking bounds so a single noisy sample has little effect.
  int sum = 0;
  for (int i = 0; i < samplesPerReading; ++i) {
    sum += analogRead(sliderPin);
    delay(5);
  }
  const int count = (sum + samplesPerReading / 2) / samplesPerReading;
  if (count < lowCount) lowCount = count;
  if (count > highCount) highCount = count;

  Serial.print("A1 ");
  printReading(count);
  Serial.print(" | Min ");
  printReading(lowCount);
  Serial.print(" | Max ");
  printReading(highCount);
  Serial.print(" | Ref ");
  Serial.print(referenceVolts, 3);
  Serial.println(" V");
}
