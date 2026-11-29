#include <Arduino.h>
#include <IRremote.hpp>

constexpr uint8_t IR_PIN = 9;
constexpr uint8_t TRIGGER_PIN = 2;
constexpr uint32_t DEBOUNCE_MS = 25;

bool lastReading = HIGH;
bool stableState = HIGH;
bool armed = false;
uint32_t changedAt = 0;
uint32_t lastStatus = 0;
uint32_t shots = 0;

// Burst, gap, burst, gap, burst. All durations are in microseconds.
const uint16_t P1shotPattern[] = {500, 2000, 400, 1000, 800, 1000, 800};
const uint16_t P2shotPattern[] = {500, 2000, 800, 1000, 800, 1000, 400};

void setup() {
  
  IrSender.begin(IR_PIN);

  pinMode(TRIGGER_PIN, INPUT_PULLUP);
  Serial.begin(115200);

 

  lastReading = digitalRead(TRIGGER_PIN);
  stableState = lastReading;
  changedAt = millis();
  Serial.println(F("NanoIRTrigger ready: trigger D2 to GND; IR D9; 38 kHz; 600 us"));
}

void loop() {
  const uint32_t now = millis();
  const bool reading = digitalRead(TRIGGER_PIN);

  if (reading != lastReading) {
    lastReading = reading;
    changedAt = now;
  }

  if (now - changedAt >= DEBOUNCE_MS) {
    if (reading == HIGH) {
      armed = true;
    }
    if (reading != stableState) {
      stableState = reading;
      if (stableState == LOW && armed) {
        armed = false;
        IrSender.sendRaw(P1shotPattern , sizeof(P1shotPattern) / sizeof(P1shotPattern[0]) , 38);
        ++shots;

      }
    }
  }

  if (now - lastStatus >= 5000) {
    lastStatus = now;
    Serial.print(F("NanoIRTrigger running: trigger="));
    Serial.print(stableState == LOW ? F("pressed") : F("released"));
    Serial.print(F(", shots="));
    Serial.println(shots);
  }

  delay(1);
}
