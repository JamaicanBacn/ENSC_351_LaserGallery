#include <Arduino.h>
#include "USB.hpp"

bool usb_read(LedPacket &packet)
{
    constexpr unsigned long FRAME_TIMEOUT_MS = 100;
    static uint8_t frame[USB_LED_PACKET_SIZE];
    static uint8_t length = 0;
    static unsigned long lastByte = 0;

    if (length != 0 && millis() - lastByte >= FRAME_TIMEOUT_MS) {
        length = 0;
    }

    while (Serial.available() > 0) {
        const int byte = Serial.read();
        if (byte < 0) {
            break;
        }
        lastByte = millis();

        if ((length == 0 && byte != USB_START) ||
            (length == 1 && byte != USB_LED_COMMAND) ||
            (length == 2 && byte != USB_LED_PAYLOAD_SIZE) ||
            (length == 3 && byte >= USB_LED_COUNT)) {
            // An invalid header or pixel index can also be the next start byte.
            length = (byte == USB_START) ? 1 : 0;
            continue;
        }

        frame[length++] = static_cast<uint8_t>(byte);
        if (length == USB_LED_PACKET_SIZE) {
            packet = {frame[3], frame[4], frame[5], frame[6]};
            length = 0;
            return true;
        }
    }
    return false;
}
