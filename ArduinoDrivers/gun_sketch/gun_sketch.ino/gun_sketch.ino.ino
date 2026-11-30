#include <Arduino.h>
#include <avr/sleep.h>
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

  pinMode(TRIGGER_PIN, INPUT_PULLUP);
  pinMode(LED_BUILTIN, OUTPUT);
  set_sleep_mode(SLEEP_MODE_PWR_DOWN);
}

void onTriggerWake() {
    detachInterrupt(digitalPinToInterrupt(TRIGGER_PIN));
}

void sleepUntilTrigger() {
    const uint8_t triggerInterrupt = digitalPinToInterrupt(TRIGGER_PIN);

    noInterrupts();
    attachInterrupt(triggerInterrupt, onTriggerWake, LOW);

    // If the trigger is already pressed, handle it without sleeping.
    if (digitalRead(TRIGGER_PIN) == HIGH) {
        sleep_enable();
        interrupts();
        sleep_cpu();
        sleep_disable();
    } else {
        interrupts();
    }

    detachInterrupt(triggerInterrupt);
}

void loop() {
  sleepUntilTrigger();

  // Debounce the press while the Nano is awake.
  delay(DEBOUNCE_MS);
  if (digitalRead(TRIGGER_PIN) != LOW) {
    return;
  }

  IrSender.sendRaw(
      P2shotPattern,
      sizeof(P1shotPattern) / sizeof(P1shotPattern[0]),
      38
  );

  ++shots;
  Serial.print(F("Shot "));
  Serial.println(shots);
  Serial.flush();

  // Stay awake until the trigger has been released for 25 ms.
  do {
    while (digitalRead(TRIGGER_PIN) == LOW) {
      delay(1);
    }
    delay(DEBOUNCE_MS);
  } while (digitalRead(TRIGGER_PIN) == LOW);
}