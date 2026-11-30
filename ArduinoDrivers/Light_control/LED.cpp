#include <Adafruit_NeoPixel.h>
#include "LED.hpp"

static constexpr uint8_t DATA_PIN = 6;
static Adafruit_NeoPixel pixels(USB_LED_COUNT * LED_PER_RING, DATA_PIN, NEO_GRB + NEO_KHZ800);

void led_init()
{
    pixels.begin();
    pixels.clear();
    pixels.show();
}

void led_apply(const LedPacket &packet)
{
    for( int led_index = 0; led_index < LED_PER_RING; led_index++)
    {
        pixels.setPixelColor(packet.index * LED_PER_RING + led_index, packet.red, packet.green, packet.blue);
    }
    pixels.show();
}
