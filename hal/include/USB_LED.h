#ifndef LASER_GALLERY_USB_LED_H
#define LASER_GALLERY_USB_LED_H

#include "../../ArduinoDrivers/Light_control/USB_protocol.h"

int usb_led_open(const char *path);
int usb_led_send(int fd, unsigned char index, unsigned char red,
                 unsigned char green, unsigned char blue);

#endif
