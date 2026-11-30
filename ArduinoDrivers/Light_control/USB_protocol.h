#ifndef LASER_GALLERY_USB_PROTOCOL_H
#define LASER_GALLERY_USB_PROTOCOL_H

// Wire format: start, command, payload length, pixel index, red, green, blue.
enum {
    USB_START = 0xAA,
    USB_LED_COMMAND = 0x00,
    USB_LED_PAYLOAD_SIZE = 4,
    USB_LED_PACKET_SIZE = 3 + USB_LED_PAYLOAD_SIZE,
    USB_LED_APPLIED = 0x11,
    USB_LED_COUNT = 7,
    USB_LED_BAUD = 115200
};

#endif
