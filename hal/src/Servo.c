 #define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <time.h>

#include "Servo.h"

#define SERVOPERIOD 20000000LL
#define STARTANGLE 0
#define ENDANGLE 135
#define DELAY 20000000L

#define PWMPATH "/dev/hat/pwm/GPIO12/"
#define PWMENABLE PWMPATH "enable"
#define PWMPERIOD PWMPATH "period"
#define PWMDUTY PWMPATH "duty_cycle"

static int pwmwrite(const char *path, long long value)
{
    FILE *f = fopen(path, "w");

    if( f == NULL){

        perror(path);
        return -1;
    }
       if (fprintf(f, "%lld", value) < 0)
    {
        perror(path);
        fclose(f);
        return -1;
    }

     if (fclose(f) != 0)
    {
        perror(path);
        return -1;
    }

    return 0;
    
}


static int servoinitalize(void){

if(pwmwrite(PWMPERIOD,SERVOPERIOD) != 0){
    return -1;
}

if(pwmwrite(PWMDUTY,500000) != 0){
    return -1;
} 

if(pwmwrite(PWMENABLE, 1)!= 0){
    return -1;
}

return 0;

}


static int servoAngle(int angle){

 long long duty;

    if (angle < 0 || angle > 180)
        return -1;

    duty = 500000 + (angle * 2000000LL / 180);

    return pwmwrite(PWMDUTY, duty);

}

static void servoDelay(void){

   const struct timespec delay = {
        .tv_sec = 0,
        .tv_nsec = DELAY
    };

   nanosleep(&delay, NULL); 


}


void servoOpen(void){

    for (int angle = STARTANGLE; angle <=ENDANGLE; angle++){
        if( servoAngle(angle) !=0){
            return;
        }
        servoDelay();

    }

}

void servoClose(void){

 for (int angle = ENDANGLE; angle >=STARTANGLE; angle--){
        if( servoAngle(angle) !=0){
            return;
        }
        servoDelay();

    }

}

void Runservo(void){

if(servoinitalize() !=0){
    return;
}
servoAngle(STARTANGLE);

struct timespec delay = {
.tv_sec = 2, .tv_nsec = 0

};

nanosleep(&delay,NULL);

servoOpen();
delay.tv_sec = 1;
nanosleep(&delay,NULL);

servoClose();


}