#include <Arduino.h>
#include "LED.hpp"
#include "USB.hpp"

void setup()
{
    led_init();
    Serial.begin(USB_LED_BAUD);
}

void loop()
{
    LedPacket packet;
    while (usb_read(packet)) {
        led_apply(packet);
        Serial.write(USB_LED_APPLIED);
    }
}
