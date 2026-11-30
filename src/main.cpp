// Lesson 1 — Blink: turn the onboard LED on and off, forever.

#include <Arduino.h>

void setup() {
  pinMode(LED_PIN, OUTPUT);      // LED_PIN = 2, set in platformio.ini build_flags
}

void loop() {
  // onboard LED is active-low: LOW = on, HIGH = off
  digitalWrite(LED_PIN, LOW);    // LED on
  delay(200);                    // wait 200 ms
  digitalWrite(LED_PIN, HIGH);   // LED off
  delay(800);                    // wait 800 ms
}
