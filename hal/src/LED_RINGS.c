#include "LED_RINGS.h"
#include "USB_LED.h"

// Limit the current step when a target switches from idle blue to white.
enum { MAX_LED_CHANNEL = 64 };

static int usb_fd = -1;
static pthread_mutex_t led_lock = PTHREAD_MUTEX_INITIALIZER;
static RGB extra_pixels[USB_LED_COUNT - RINGS];

LED LED_RINGS[RINGS] = {0};

static RGB *pixel_color(int index)
{
    if (index < RINGS) {
        return &LED_RINGS[index].rgb;
    }
    return &extra_pixels[index - RINGS];
}

static uint8_t limited_channel(uint8_t value)
{
    return (value * MAX_LED_CHANNEL + 127) / 255;
}

// Hold led_lock across each packet and its acknowledgement.
static void write_usb_pixel(int index, RGB rgb)
{
    if (usb_led_send(usb_fd, index, limited_channel(rgb.R),
                     limited_channel(rgb.G), limited_channel(rgb.B)) < 0) {
        perror("USB LED update");
        exit(EXIT_FAILURE);
    }
}

void led_init()
{
    const char *serial_path = getenv("LASER_GALLERY_LED_SERIAL");
    if (!serial_path || !*serial_path) {
        serial_path = "/dev/serial/by-id/usb-Arduino__www.arduino.cc__0043_13448474939351119886-if00";
    }

    pthread_mutex_lock(&led_lock);
    if (usb_fd >= 0) {
        pthread_mutex_unlock(&led_lock);
        return;
    }

    usb_fd = usb_led_open(serial_path);
    if (usb_fd < 0) {
        perror(serial_path);
        exit(EXIT_FAILURE);
    }

    for (int ring = 0; ring < RINGS; ++ring) {
        LED_RINGS[ring].RING_NUMBER = ring;
    }
    for (int pixel = 0; pixel < USB_LED_COUNT; ++pixel) {
        *pixel_color(pixel) = OFF;
        write_usb_pixel(pixel, OFF);
    }
    pthread_mutex_unlock(&led_lock);
}

void set_led(int pixel, RGB rgb)
{
    if (pixel < 0 || pixel >= USB_LED_COUNT) {
        return;
    }

    pthread_mutex_lock(&led_lock);
    if (usb_fd >= 0) {
        *pixel_color(pixel) = rgb;
        write_usb_pixel(pixel, rgb);
    }
    pthread_mutex_unlock(&led_lock);
}

void update_leds()
{
    pthread_mutex_lock(&led_lock);
    if (usb_fd >= 0) {
        for (int pixel = 0; pixel < USB_LED_COUNT; ++pixel) {
            write_usb_pixel(pixel, *pixel_color(pixel));
        }
    }
    pthread_mutex_unlock(&led_lock);
}

void led_close()
{
    pthread_mutex_lock(&led_lock);
    if (usb_fd >= 0) {
        close(usb_fd);
        usb_fd = -1;
    }
    pthread_mutex_unlock(&led_lock);
}
