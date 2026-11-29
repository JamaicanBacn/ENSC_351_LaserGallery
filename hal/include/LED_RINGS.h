
#ifndef LED_RINGS_H
#define LED_RINGS_H

#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

#include <stdlib.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/ioctl.h>


// Some base colours for RGB STRUCT

#define RED     (RGB){ 255 , 0   , 0   }
#define GREEN   (RGB){ 0   , 255 , 0   }
#define BLUE    (RGB){ 0   , 0   , 255 }
#define PURPLE  (RGB){ 128 , 0   , 255 }
#define WHITE   (RGB){ 255 , 255 , 255 }
#define YELLOW  (RGB){ 255 , 255 , 0   }
#define CYAN    (RGB){ 0   , 255 , 255 }
#define OFF     (RGB){ 0   , 0   , 0   }



enum { RINGS = 6 };



typedef struct 
{

    uint8_t R;
    uint8_t G;
    uint8_t B;

} RGB;

typedef struct 
{
    uint8_t RING_NUMBER;
    RGB rgb;

} LED;

extern LED LED_RINGS[RINGS];

void led_init();
void set_led( int ring , RGB rgb);
void update_leds();
void led_close();

#endif
