#ifndef LASER_GALLERY_ARDUINO_USB_HPP
#define LASER_GALLERY_ARDUINO_USB_HPP

#include <stdint.h>
#include "USB_protocol.h"

struct LedPacket {
    uint8_t index;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
};

bool usb_read(LedPacket &packet);

#endif
