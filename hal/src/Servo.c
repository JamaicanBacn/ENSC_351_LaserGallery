#define _POSIX_C_SOURCE 200809L

#include "Servo.h"

#include <errno.h>
#include <stdio.h>
#include <time.h>

#define PWM_PATH "/dev/hat/pwm/GPIO12/"

enum {
    PERIOD_NS = 20000000,
    MIN_PULSE_NS = 500000,
    PULSE_RANGE_NS = 2000000,
    CLOSED_ANGLE = 0,
    OPEN_ANGLE = 135
};

static int current_angle = CLOSED_ANGLE;

static int pwm_write(const char *attribute, int value)
{
    FILE *file = fopen(attribute, "w");
    if (!file) {
        perror(attribute);
        return -1;
    }

    if (fprintf(file, "%d", value) < 0) {
        perror(attribute);
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        perror(attribute);
        return -1;
    }
    return 0;
}

int servoInit(void)
{
    if (pwm_write(PWM_PATH "period", PERIOD_NS) < 0 ||
        pwm_write(PWM_PATH "duty_cycle", MIN_PULSE_NS) < 0 ||
        pwm_write(PWM_PATH "enable", 1) < 0) {
        return -1;
    }
    current_angle = CLOSED_ANGLE;
    return 0;
}

static int servo_move(int destination)
{
    while (current_angle != destination) {
        int next_angle = current_angle + (current_angle < destination ? 1 : -1);
        int pulse_ns = MIN_PULSE_NS + next_angle * PULSE_RANGE_NS / 180;
        if (pwm_write(PWM_PATH "duty_cycle", pulse_ns) < 0) {
            return -1;
        }
        current_angle = next_angle;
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

int servoOpen(void)
{
    return servo_move(OPEN_ANGLE);
}

int servoClose(void)
{
    return servo_move(CLOSED_ANGLE);
}
