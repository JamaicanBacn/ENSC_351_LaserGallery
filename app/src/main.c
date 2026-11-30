

#include "LED_RINGS.h"
#include "IR_receiver.h"
#include "audioMixer.h"
#include "Target.h"
#include "audio.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <time.h>

#define GPIO_PATH   "/dev/gpiochip2"
#define SECOND 1000000

// The board has one servo on GPIO12, attached to mummy target 1.
enum { SERVO_TARGET_INDEX = 2, SERVO_TEST_WINDOW_MS = 5000 };


const GPIOCHIP0_OFFSETS gpiochip0_offsets = {
    .GPIO_2_OFFSET  = 18,
    .GPIO_3_OFFSET  = 17,
    .GPIO_7_OFFSET  = 9,
    .GPIO_8_OFFSET  = 0,
    .GPIO_9_OFFSET  = 4,
    .GPIO_10_OFFSET = 3,
    .GPIO_11_OFFSET = 2,
    .GPIO_23_OFFSET = 7,
    .GPIO_24_OFFSET = 10
};

const GPIOCHIP1_OFFSETS gpiochip1_offsets = {
    .GPIO_4_OFFSET  = 38,
    .GPIO_22_OFFSET = 41,
    .GPIO_25_OFFSET = 42,
    .GPIO_26_OFFSET = 36,
    .GPIO_27_OFFSET = 33
};

const GPIOCHIP2_OFFSETS gpiochip2_offsets = {
    .GPIO_5_OFFSET  = 15,
    .GPIO_6_OFFSET  = 17,
    .GPIO_12_OFFSET = 16,
    .GPIO_13_OFFSET = 18,
    .GPIO_14_OFFSET = 14,
    .GPIO_15_OFFSET = 13,
    .GPIO_16_OFFSET = 7,
    .GPIO_17_OFFSET = 8,
    .GPIO_18_OFFSET = 11,
    .GPIO_19_OFFSET = 12,
    .GPIO_20_OFFSET = 10,
    .GPIO_21_OFFSET = 9
};

static const uint32_t target_offsets[RINGS] = {
    gpiochip2_offsets.GPIO_14_OFFSET,
    gpiochip2_offsets.GPIO_15_OFFSET,
    gpiochip2_offsets.GPIO_18_OFFSET,
    gpiochip2_offsets.GPIO_17_OFFSET,
    gpiochip2_offsets.GPIO_20_OFFSET,
    gpiochip2_offsets.GPIO_21_OFFSET
};

TargetEntity Targets[RINGS];
enum TargetTypes Types[RINGS] = {

    MUMMY_TYPE,
    POT_TYPE,
    MUMMY_TYPE,
    POT_TYPE,
    MUMMY_TYPE,
    POT_TYPE

};

int CompleteGameClean(void);
void GameSetup(void);
void InitTargets();

void Game1();
void Game2();
void Game3();
void Game5();
void Game6();

static int test_ring(int ring)
{
    led_init();
    for (int i = 0; i < RINGS; ++i) {
        set_led(i, BLUE);
    }

    TargetEntity target = {.TargetNumber = LED_RINGS[ring].RING_NUMBER};
    printf("Flashing only ring %d (first blue/green, then yellow/white)\n", ring + 1);
    fflush(stdout);
    flash_seq(&target, BLUE, GREEN);
    flash_seq(&target, YELLOW, WHITE);
    DeactivateTarget(&target);
    led_close();
    return EXIT_SUCCESS;
}

static uint64_t monotonic_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + (uint64_t)now.tv_nsec;
}

static int test_ir(int target)
{
    IRReceiver receiver;
    if (ir_receiver_init(&receiver, GPIOCHIP_2_PATH, target_offsets[target]) < 0) {
        return EXIT_FAILURE;
    }
    if (ir_receiver_prepare(&receiver) < 0) {
        ir_receiver_cleanup(&receiver);
        return EXIT_FAILURE;
    }

    printf("Listening to target %d (GPIO line %u) for 10 seconds\n",
           target + 1, receiver.offset);
    fflush(stdout);
    uint64_t start_ns = monotonic_ns();
    uint64_t deadline_ns = start_ns + UINT64_C(10000000000);
    unsigned int hits = 0;
    int result = NO_HIT;
    while (monotonic_ns() < deadline_ns) {
        uint64_t hit_stamp_ns;
        result = read_IR_REC(&receiver, start_ns, deadline_ns, &hit_stamp_ns);
        if (result < 0) {
            break;
        }
        if (result == P1_HIT || result == P2_HIT) {
            ++hits;
            printf("Player %d hit\n", result);
            fflush(stdout);
        }
    }
    printf("GPIO edges read: %" PRIu64 ", decoded hits: %u\n", receiver.edges_read, hits);
    ir_receiver_cleanup(&receiver);
    return result < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

static int test_servo(int index)
{
    if (index != SERVO_TARGET_INDEX) {
        fprintf(stderr, "The GPIO12 servo is assigned to target %d.\n",
                SERVO_TARGET_INDEX + 1);
        return EXIT_FAILURE;
    }

    IRReceiver receiver;
    if (ir_receiver_init(&receiver, GPIOCHIP_2_PATH, target_offsets[index]) < 0) {
        return EXIT_FAILURE;
    }

    led_init();
    TargetEntity target;
    EntityInit(&target, &receiver, &LED_RINGS[index], NULL, NULL);
    printf("Opening mummy %d. Once its LED turns red, aim the IR remote at it or wait %d seconds.\n",
           index + 1, SERVO_TEST_WINDOW_MS / 1000);
    fflush(stdout);

    int error = ServoActivateTarget(&target, SERVO_TEST_WINDOW_MS, 0);
    int result = -1;
    if (error != 0) {
        fprintf(stderr, "Could not start servo test: %s\n", strerror(error));
    } else {
        result = WaitForTarget(&target);
        if (result < 0) {
            fprintf(stderr, "Servo test failed during the PWM or IR operation.\n");
        } else if (result == NO_HIT) {
            puts("Timed out. Servo closed.");
        } else {
            printf("Player %d hit. Servo closed.\n", result);
        }
    }
    led_close();
    ir_receiver_cleanup(&receiver);
    return result < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}

static void sleepForMs(long long delayInMs)
{
    const long long NS_PER_MS = 1000 * 1000;
    const long long NS_PER_SECOND = 1000000000;
    long long delayNs = delayInMs * NS_PER_MS;
    int seconds = delayNs / NS_PER_SECOND;
    int nanoseconds = delayNs % NS_PER_SECOND;
    struct timespec reqDelay = {seconds, nanoseconds};
    nanosleep(&reqDelay, (struct timespec *) NULL);
}

int main(int argc, char *argv[])
{
    if (argc != 1) {
        if (argc == 3) {
            char *end;
            long target = strtol(argv[2], &end, 10);
            if (*end == '\0' && target >= 1 && target <= RINGS) {
                int index = (int)target - 1;
                if (strcmp(argv[1], "--test-ring") == 0) {
                    return test_ring(index);
                }
                if (strcmp(argv[1], "--test-ir") == 0) {
                    return test_ir(index);
                }
                if (strcmp(argv[1], "--test-servo") == 0 ||
                    strcmp(argv[1], "--test-Servo") == 0) {
                    return test_servo(index);
                }
            }
        }
        fprintf(stderr, "Usage: %s [--test-ring 1-%d | --test-ir 1-%d | --test-servo %d]\n",
                argv[0], RINGS, RINGS, SERVO_TARGET_INDEX + 1);
        return EXIT_FAILURE;
    }

    GameSetup();

    int status = EXIT_SUCCESS; 
    int error = 0;


    error = ActivateTarget(&Targets[0], 5000, 10);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 5: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }

    WaitForTarget(&Targets[0]);
    sleepForMs(5000);

    error = ActivateTarget(&Targets[1], 5000, 10);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 5: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }
    
    WaitForTarget(&Targets[1]);
    sleepForMs(5000);

    error = ServoActivateTarget(&Targets[SERVO_TARGET_INDEX], 5000, 50);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 1: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }

    WaitForTarget(&Targets[2]);
    sleepForMs(5000);


   error = ActivateTarget(&Targets[3], 5000, 10);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 5: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }

    WaitForTarget(&Targets[3]);
    sleepForMs(5000);


   error = ActivateTarget(&Targets[4], 5000, 10);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 5: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }

    WaitForTarget(&Targets[4]);
    sleepForMs(5000);

    error = ActivateTarget(&Targets[5], 5000, 10);
    if (error != 0) {
        fprintf(stderr, "Could not activate target 1: %s\n", strerror(error));
        status = EXIT_FAILURE;
    }

    WaitForTarget(&Targets[5]);
    sleepForMs(5000);



    if (CompleteGameClean() != 0) {
        status = EXIT_FAILURE;
    }


    printf("FINAL SCORES: Player1 -> %" PRIu64 ", Player2 -> %" PRIu64 "\n", P1_points, P2_points);
    return status;
}

int CompleteGameClean(void)
{
    int status = 0;
    for (int i = 0; i < RINGS; ++i) {
        if (WaitForTarget(&Targets[i]) < 0) {
            fprintf(stderr, "Hardware error on target %d\n", i + 1);
            status = -1;
        }
    }

    audio_cleanup();

    for (int i = 0; i < RINGS; ++i) {
        ir_receiver_cleanup(&receivers[i]);
    }

    END();
    return status;
}

void InitTarget( int TargetIndex , enum TargetTypes type)
{
    switch( type )
    {
        case MUMMY_TYPE:
            EntityInit(&Targets[TargetIndex] , &receivers[TargetIndex] , &LED_RINGS[TargetIndex] , &sounds[AUDIO_MUMMY_HIT] , &sounds[AUDIO_MUMMY_SPAWN]);
            break;
        case POT_TYPE:
            EntityInit(&Targets[TargetIndex] , &receivers[TargetIndex] , &LED_RINGS[TargetIndex] , &sounds[AUDIO_POT_BREAK] , &sounds[AUDIO_POT_SPAWN]);
            break;
        default:
            perror("EntityInit did not receive type");
            exit(1);
    }
}

void GameSetup(void)
{

    audio_init();
    led_init();
    AudioMixer_queueSound(&sounds[AUDIO_GAME_MUSIC]);
 

    //Init all of the receivers

    for( int i = 0; i < RINGS ; i++)
    {
        if( ir_receiver_init( &receivers[i] , GPIOCHIP_2_PATH , target_offsets[i]) < 0 )
        {
            exit(1);
        }
    }

    for(int TargetNumber = 0; TargetNumber < RINGS ; TargetNumber++)
    {
        InitTarget( TargetNumber , Types[TargetNumber]);
    } 


}