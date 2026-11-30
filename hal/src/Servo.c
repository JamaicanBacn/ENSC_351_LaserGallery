#define _POSIX_C_SOURCE 200809L

#include "Servo.h"

#include <errno.h>
#include <stdio.h>
#include <time.h>

static const char *const pwm_paths[SERVO_COUNT] = {
    "/dev/hat/pwm/GPIO12/",
    "/dev/hat/pwm/GPIO13/"
};

enum {
    PERIOD_NS = 20000000,
    MIN_PULSE_NS = 500000,
    PULSE_RANGE_NS = 2000000,
    CLOSED_ANGLE = 0,
    OPEN_ANGLE = 135,
    BOB_ANGLE = 100
};

static int current_angle[SERVO_COUNT];

static int pwm_write(int servo, const char *attribute, int value)
{
    char path[64];
    snprintf(path, sizeof(path), "%s%s", pwm_paths[servo], attribute);

    FILE *file = fopen(path, "w");
    if (!file) {
        perror(path);
        return -1;
    }

    if (fprintf(file, "%d", value) < 0) {
        perror(path);
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        perror(path);
        return -1;
    }
    return 0;
}

static int write_angle(int servo, int angle)
{
    if (pwm_write(servo, "duty_cycle", MIN_PULSE_NS + angle * PULSE_RANGE_NS / 180) < 0) {
        return -1;
    }
    current_angle[servo] = angle;
    return 0;
}

int servoInit(int servo)
{
    if (pwm_write(servo, "period", PERIOD_NS) < 0 ||
        write_angle(servo, CLOSED_ANGLE) < 0 ||
        pwm_write(servo, "enable", 1) < 0) {
        return -1;
    }
    return 0;
}

static int servo_move(int servo, int destination)
{
    while (current_angle[servo] != destination) {
        int next_angle = current_angle[servo] + (current_angle[servo] < destination ? 1 : -1);
        if (write_angle(servo, next_angle) < 0) {
            return -1;
        }
        struct timespec delay = {.tv_nsec = PERIOD_NS};
        while (nanosleep(&delay, &delay) < 0) {
            if (errno != EINTR) {
                perror("servo delay");
                return -1;
            }
        }
    }
    return 0;
}

int servoOpen(int servo)
{
    return servo_move(servo, OPEN_ANGLE);
}

int servoClose(int servo)
{
    return servo_move(servo, CLOSED_ANGLE);
}

int servoBob(int servo, bool up)
{
    return write_angle(servo, up ? OPEN_ANGLE : BOB_ANGLE);
}
