#ifndef LASER_GALLERY_ARDUINO_LED_HPP
#define LASER_GALLERY_ARDUINO_LED_HPP

#define LED_PER_RING 8

#include "USB.hpp"

void led_init();
void led_apply(const LedPacket &packet);

#endif
