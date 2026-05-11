#include <Arduino.h>

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("Sprout ESP32 v1 started");
}

void loop() {
  Serial.println("running...");
  delay(1000);
}