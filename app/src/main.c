

#include "LED_RINGS.h"
#include "IR_receiver.h"
#include "audioMixer.h"
#include "Target.h"
#include "audio.h"
#include "rotaryEncoder.h"
#include "GameUi.h"
#include "GameModes.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>
#include <time.h>

#define GPIO_PATH   "/dev/gpiochip2"
#define SECOND 1000000

// The single GPIO12 servo is attached to mummy target 3.
enum {
    SERVO_TARGET_INDEX = 2,
    HIT_WINDOW_MS = 5000,
    ROUND_MS = 60000,
    UI_POLL_MS = 100
};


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

static void CompleteGameClean(void);
static int play_round(void);
void GameSetup(void);
void InitTargets();

static int Game1(void); static int Game2(void); static int Game3(void);
static int Game4(void);
static unsigned int chosen_game = 1;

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
           index + 1, HIT_WINDOW_MS / 1000);
    fflush(stdout);

    int error = ServoActivateTarget(&target, HIT_WINDOW_MS, 0);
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

static void wait_before_next_target(unsigned int next, unsigned int gap_ms)
{
    uint64_t deadline = monotonic_ns() + gap_ms * UINT64_C(1000000);
    GameUi_setStage(UI_GAP, next, deadline, gap_ms);
    while (!GameUi_endRequested()) {
        uint64_t now = monotonic_ns();
        if (now >= deadline) break;
        uint64_t remaining = deadline - now;
        long ns = remaining < UI_POLL_MS * UINT64_C(1000000)
            ? (long)remaining : UI_POLL_MS * 1000000L;
        if (ns > 0) { struct timespec delay = {.tv_nsec = ns}; nanosleep(&delay, NULL); }
    }
}

int main(int argc, char *argv[])
{
    if (argc == 1) {
        return GameUi_launch();
    }
    if ((argc == 2 || argc == 3) && strcmp(argv[1], "--play") == 0) {
        if (argc == 3) {
            char *end;
            long mode = strtol(argv[2], &end, 10);
            if (*argv[2] == '\0' || *end != '\0' || mode < 1 || mode > GAME_MODE_COUNT) {
                fprintf(stderr, "Game must be between 1 and 4.\n");
                return EXIT_FAILURE;
            }
            chosen_game = (unsigned int)mode;
        }
        int result = GameUi_runRound(play_round);
        /* Hardware and audio are already cleaned up; avoid slow library exit hooks. */
        fflush(stdout);
        _Exit(result);
    }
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
    fprintf(stderr, "Usage: %s [--play | --test-ring 1-%d | --test-ir 1-%d | --test-servo %d]\n",
            argv[0], RINGS, RINGS, SERVO_TARGET_INDEX + 1);
    return EXIT_FAILURE;
}

static int run_mode(unsigned int number)
{
    const GameMode *mode = GameModes_get(number);
    uint64_t deadline = monotonic_ns() + ROUND_MS * UINT64_C(1000000);
    uint32_t random_state = (uint32_t)monotonic_ns();
    unsigned int previous = RINGS, turn = 0;
    int status = EXIT_SUCCESS;
    Target_setScoringMode(number);
    GameUi_setRoundDeadline(deadline);
    while (!GameUi_endRequested()) {
        uint64_t now = monotonic_ns();
        if (now >= deadline || (deadline - now) / UINT64_C(1000000) < 1000) break;
        unsigned int target_index = GameModes_next(mode, turn++, previous, &random_state);
        /* Quick Draw and Curse Streak skip the mummy inside the coffin. */
        if (number <= 2 && target_index == SERVO_TARGET_INDEX) continue;
        previous = target_index;
        /* Target 3's servo needs time to open and close; do not start it in the last six seconds. */
        if (target_index == SERVO_TARGET_INDEX && deadline - now < UINT64_C(6000000000)) break;
        unsigned int window = number == 2 ? GameModes_curseWindow(Target_getStreak()) : mode->window_ms;
        uint64_t available = (deadline - now) / UINT64_C(1000000);
        if (target_index == SERVO_TARGET_INDEX) available -= 5400;
        if (available < window) window = (unsigned int)available;
        if (window < 1000) break;
        TargetEntity *target = &Targets[target_index];
        GameUi_setStage(UI_ACTIVATING, target_index, 0, 0);
        int error = target_index == SERVO_TARGET_INDEX
            ? ServoActivateTarget(target, window, 50)
            : ActivateTarget(target, window, 10);
        if (error != 0) {
            fprintf(stderr, "Could not activate target %u: %s\n", target_index + 1, strerror(error));
            status = EXIT_FAILURE;
            break;
        }
        if (WaitForTarget(target) < 0) {
            fprintf(stderr, "Hardware error on target %u\n", target_index + 1);
            status = EXIT_FAILURE;
            break;
        }
        now = monotonic_ns();
        if (now >= deadline || GameUi_endRequested()) break;
        unsigned int gap = number == 2 ? GameModes_curseGap(Target_getStreak(), &random_state)
                                       : GameModes_gap(mode, &random_state);
        uint64_t remaining = (deadline - now) / UINT64_C(1000000);
        if (gap > remaining) gap = (unsigned int)remaining;
        if (gap) wait_before_next_target(target_index, gap);
    }
    return status;
}
static int Game1(void) { return run_mode(1); }
static int Game2(void) { return run_mode(2); }
static int Game3(void) { return run_mode(3); }
static int Game4(void) { return run_mode(4); }

static int play_round(void)
{
    static int (*const games[])(void) = {Game1, Game2, Game3, Game4};
    GameSetup();
    int status = games[chosen_game - 1]();
    GameUi_setStage(UI_FINISHING, 0, 0, 0);
    if (status == EXIT_SUCCESS) {
        AudioMixer_playExclusive(&sounds[AUDIO_CELEBRATION]);
        /* Let the ending sound finish before the mixer is shut down. */
        uint64_t duration_ns = (uint64_t)sounds[AUDIO_CELEBRATION].numSamples * UINT64_C(1000000000) / 44100 + UINT64_C(150000000);
        uint64_t celebration_end = monotonic_ns() + duration_ns;
        while (monotonic_ns() < celebration_end && !GameUi_skipCelebration()) {
            struct timespec delay = { .tv_nsec = 20000000L };
            nanosleep(&delay, NULL);
        }
    }
    CompleteGameClean();
    uint64_t player1, player2;
    Target_getScores(&player1, &player2);
    printf("FINAL SCORES: Player1 -> %" PRIu64 ", Player2 -> %" PRIu64 "\n", player1, player2);
    return status;
}

static void CompleteGameClean(void)
{
    RotaryEncoder_stop();
    audio_cleanup();
    for (int i = 0; i < RINGS; ++i) {
        ir_receiver_cleanup(&receivers[i]);
    }
    END();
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

static void adjust_volume_for_encoder(int direction)
{
    AudioMixer_adjustVolume(direction * 5);
    GameUi_setVolume(AudioMixer_getVolume());
}

void GameSetup(void)
{

    audio_init();
    GameUi_setVolume(AudioMixer_getVolume());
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

    if (RotaryEncoder_start(GPIOCHIP_2_PATH, gpiochip2_offsets.GPIO_5_OFFSET,
                            gpiochip2_offsets.GPIO_13_OFFSET, adjust_volume_for_encoder) < 0) {
        perror("Rotary encoder");
    }
}
