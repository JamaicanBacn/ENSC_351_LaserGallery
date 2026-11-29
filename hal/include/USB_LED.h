#ifndef LASER_GALLERY_USB_LED_H
#define LASER_GALLERY_USB_LED_H

enum {
    USB_START = 0xAA,
    USB_LED_COMMAND = 0x00,
    USB_LED_PAYLOAD_SIZE = 4,
    USB_LED_PACKET_SIZE = 3 + USB_LED_PAYLOAD_SIZE,
    USB_LED_APPLIED = 0x11,
    USB_LED_COUNT = 7,
    USB_LED_BAUD = 115200
};

#define LASER_GALLERY_LED_SERIAL "usb-Arduino__www.arduino.cc__0043_13448474939351119886-if00"

int usb_led_open(const char *path);
int usb_led_send(int fd, unsigned char index, unsigned char red,
                 unsigned char green, unsigned char blue);

#endif
