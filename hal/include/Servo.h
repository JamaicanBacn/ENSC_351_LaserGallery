#ifndef LASER_GALLERY_SERVO_H
#define LASER_GALLERY_SERVO_H

#include <stdbool.h>

// Servo 0 signal on GPIO12 (hat-32), servo 1 signal on GPIO13 (hat-33).
enum { SERVO_COUNT = 2 };

int servoInit(int servo);
int servoOpen(int servo);
int servoClose(int servo);
// Jump straight to the top (up) or bottom of the head bob.
int servoBob(int servo, bool up);

#endif
