#include "USB_LED.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

enum { PACKET_TIMEOUT_MS = 500, BOARD_RESET_SECONDS = 2 };

int usb_led_open(const char *path)
{
    int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }

    struct termios settings;
    if (tcgetattr(fd, &settings) == 0) {
        cfmakeraw(&settings);
        settings.c_cflag &= ~(CSTOPB | CRTSCTS);
        settings.c_cflag |= CLOCAL | CREAD;
        if (cfsetspeed(&settings, B115200) == 0 &&
            tcsetattr(fd, TCSANOW, &settings) == 0) {
            // Opening USB serial can reset Arduino boards with a serial bridge.
            struct timespec delay = {.tv_sec = BOARD_RESET_SECONDS};
            int result;
            do {
                result = nanosleep(&delay, &delay);
            } while (result < 0 && errno == EINTR);
            if (result == 0 && tcflush(fd, TCIOFLUSH) == 0) {
                return fd;
            }
        }
    }

    int error = errno;
    close(fd);
    errno = error;
    return -1;
}

static int64_t monotonic_ms(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) {
        return -1;
    }
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static int wait_for_serial(int fd, short events, int64_t deadline)
{
    struct pollfd serial = {.fd = fd, .events = events};
    for (;;) {
        int64_t now = monotonic_ms();
        if (now < 0) {
            return -1;
        }
        if (now >= deadline) {
            errno = ETIMEDOUT;
            return -1;
        }
        int result = poll(&serial, 1, (int)(deadline - now));
        if (result > 0) {
            if (serial.revents & events) {
                return 0;
            }
            errno = EIO;
            return -1;
        }
        if (result < 0 && errno != EINTR) {
            return -1;
        }
    }
}

int usb_led_send(int fd, unsigned char index, unsigned char red,
                 unsigned char green, unsigned char blue)
{
    if (index >= USB_LED_COUNT) {
        errno = EINVAL;
        return -1;
    }

    const uint8_t frame[] = {
        USB_START, USB_LED_COMMAND, USB_LED_PAYLOAD_SIZE, index, red, green, blue
    };
    int64_t deadline = monotonic_ms();
    if (deadline < 0) {
        return -1;
    }
    deadline += PACKET_TIMEOUT_MS;

    size_t sent = 0;
    while (sent < sizeof frame) {
        if (wait_for_serial(fd, POLLOUT, deadline) < 0) {
            return -1;
        }
        ssize_t count = write(fd, frame + sent, sizeof frame - sent);
        if (count > 0) {
            sent += (size_t)count;
        } else if (count < 0 && errno != EINTR && errno != EAGAIN) {
            return -1;
        }
    }

    for (;;) {
        if (wait_for_serial(fd, POLLIN, deadline) < 0) {
            return -1;
        }
        uint8_t response;
        ssize_t count = read(fd, &response, 1);
        if (count == 1 && response == USB_LED_APPLIED) {
            return 0;
        }
        if (count < 0 && errno != EINTR && errno != EAGAIN) {
            return -1;
        }
    }
}
