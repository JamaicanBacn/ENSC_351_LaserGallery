#ifndef LASER_GALLERY_ARDUINO_LED_HPP
#define LASER_GALLERY_ARDUINO_LED_HPP

#include "USB.hpp"

void led_init();
void led_apply(const LedPacket &packet);

#endif
