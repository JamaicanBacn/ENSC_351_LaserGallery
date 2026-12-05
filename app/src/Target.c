#include "Target.h"
#include "audioMixer.h"
#include "errno.h"
#include "Servo.h"
#include "GameUi.h"
#include "GameModes.h"

#include "LED_RINGS.h"
#include <inttypes.h>
#include <stdatomic.h>

pthread_mutex_t PointMutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t target_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t target_finished = PTHREAD_COND_INITIALIZER;
static bool servo_in_use; // Protected by target_lock.

// Protected by PointMutex. Separate histories preserve simultaneous shots from both players.
static uint64_t last_hit_ns[PLAYERS][RINGS];
static unsigned int scoring_mode;
static unsigned int shared_streak;

void Target_setScoringMode(unsigned int mode)
{
    pthread_mutex_lock(&PointMutex);
    scoring_mode = mode;
    shared_streak = 0;
    pthread_mutex_unlock(&PointMutex);
}

static void *target_ir_worker(void *arg);

pthread_t LedID = 0;

uint64_t P1_points = 0;
uint64_t P2_points = 0;

atomic_bool stop = false;


unsigned int Target_getStreak(void)
{
    pthread_mutex_lock(&PointMutex);
    unsigned int streak = shared_streak;
    pthread_mutex_unlock(&PointMutex);
    return streak;
}

void EntityInit( TargetEntity* target , IRReceiver* rec , LED* led_addr , wavedata_t* hit_sound , wavedata_t* activate_sound)
{
    target->rec = rec;
    target->led = led_addr;
    target->ActivateSound = activate_sound;
    target->HitSound = hit_sound;
    target->TargetNumber = led_addr->RING_NUMBER;
    
    target->active = false;
    target->ir_result = NO_HIT;

    target->PointValue = 10;

    set_led(target->TargetNumber, BLUE);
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

static uint64_t monotonic_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);

    return (uint64_t)now.tv_sec * UINT64_C(1000000000)
         + (uint64_t)now.tv_nsec;
}

static int activate_target(TargetEntity *target, uint64_t duration_ms, uint8_t points,
                           bool uses_servo)
{
    pthread_attr_t attr;
    int error = pthread_attr_init(&attr);
    if (error != 0) {
        return error;
    }
    error = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (error != 0) {
        pthread_attr_destroy(&attr);
        return error;
    }

    pthread_mutex_lock(&target_lock);
    if (target->active || (uses_servo && servo_in_use)) {
        error = EBUSY;
    } else {
        servo_in_use |= uses_servo;
        target->uses_servo = uses_servo;
        target->active = true;
        target->duration_ms = duration_ms;
        target->PointValue = points;
        target->ir_result = NO_HIT;

        pthread_t thread;
        error = pthread_create(&thread, &attr, target_ir_worker, target);
        if (error != 0) {
            target->active = false;
            if (uses_servo) {
                servo_in_use = false;
            }
        }
    }
    pthread_mutex_unlock(&target_lock);
    pthread_attr_destroy(&attr);
    return error;
}

int ActivateTarget(TargetEntity *target, uint64_t duration_ms, uint8_t points)
{
    return activate_target(target, duration_ms, points, false);
}

int ServoActivateTarget(TargetEntity *target, uint64_t duration_ms, uint8_t points)
{
    return activate_target(target, duration_ms, points, true);
}

void Target_getScores(uint64_t *player1, uint64_t *player2)
{
    pthread_mutex_lock(&PointMutex);
    *player1 = P1_points;
    *player2 = P2_points;
    pthread_mutex_unlock(&PointMutex);
}

static bool score_hit(const TargetEntity *target, int player, uint64_t stamp_ns, uint64_t activated_ns)
{
    pthread_mutex_lock(&PointMutex);
    for (int ring = 0; ring < RINGS; ++ring) {
        uint64_t previous_ns = last_hit_ns[player][ring];
        uint64_t gap_ns = stamp_ns >= previous_ns
            ? stamp_ns - previous_ns
            : previous_ns - stamp_ns;

        // Two receivers can decode the same packet with slightly different edge timings.
        // A 1 ms window is shorter than one complete IR packet.
        if (previous_ns != 0 && gap_ns <= _1MS) {
            pthread_mutex_unlock(&PointMutex);
            return false;
        }
    }

    last_hit_ns[player][target->TargetNumber] = stamp_ns;
    uint64_t points = target->PointValue;
    if (scoring_mode == 1) {
        uint64_t elapsed_us = stamp_ns > activated_ns ? (stamp_ns - activated_ns) / 1000 : 0;
        points = GameModes_speedPoints(elapsed_us, (unsigned int)target->duration_ms);
    } else if (scoring_mode == 2) {
        points = GameModes_streakPoints(&shared_streak, 1);
        GameUi_setStreak(shared_streak);
    }
    if (player == P1_HIT) {
        P1_points += points;
    } else {
        P2_points += points;
    }
    GameUi_recordHit(target->TargetNumber, P1_points, P2_points);
    pthread_mutex_unlock(&PointMutex);
    return true;
}

static void *target_ir_worker(void *arg)
{
    TargetEntity *target = arg;
    int accepted = NO_HIT;
    bool servo_initialized = false;
    if (GameUi_endRequested()) {
        goto finished;
    }
    if (target->uses_servo) {
        if (servoInit() < 0) {
            accepted = -1;
            goto finished;
        }
        servo_initialized = true;
        if (servoOpen() < 0) {
            accepted = -1;
            goto finished;
        }
    }
    if (GameUi_endRequested()) {
        goto finished;
    }
    if (ir_receiver_prepare(target->rec) < 0) {
        accepted = -1;
        goto finished;
    }

    set_led(target->TargetNumber, RED);
    uint64_t activated_ns = monotonic_ns();
    uint64_t deadline_ns = activated_ns + target->duration_ms * UINT64_C(1000000);
    GameUi_setStage(UI_ACTIVE, target->TargetNumber, deadline_ns, (unsigned int)target->duration_ms);
    if (target->ActivateSound) {
        AudioMixer_queueSound(target->ActivateSound);
    }
    const bool trace_hits = getenv("GALLERY_TRACE_HITS") != NULL;

    while (!GameUi_endRequested() && monotonic_ns() < deadline_ns)
    {
        uint64_t hit_stamp_ns;
        int result = read_IR_REC(target->rec, activated_ns, deadline_ns, &hit_stamp_ns);

        if (result < 0) {
            accepted = -1;
            break;
        }

        if (GameUi_endRequested()) {
            break;
        }
        if (result == P1_HIT || result == P2_HIT) {
            bool scored = score_hit(target, result, hit_stamp_ns, activated_ns);
            if (trace_hits) {
                fprintf(stderr, "Target %u, GPIO %u: player %d hit at %" PRIu64 " ns (%s)\n",
                        (unsigned int)target->TargetNumber + 1, target->rec->offset,
                        result, hit_stamp_ns, scored ? "flash" : "duplicate");
            }
            if (scored) {
                accepted = result;
                /* Keep a successfully hit target active for at least one second. */
                uint64_t minimum_end = activated_ns + UINT64_C(1000000000);
                while (!target->uses_servo && !GameUi_endRequested() && monotonic_ns() < minimum_end) {
                    sleepForMs(20);
                }
                break;
            }
        }
    }
    if (accepted == NO_HIT && scoring_mode == 2 && !GameUi_endRequested()) {
        pthread_mutex_lock(&PointMutex);
        GameModes_streakPoints(&shared_streak, 0);
        GameUi_setStreak(shared_streak);
        pthread_mutex_unlock(&PointMutex);
    }

finished:
    GameUi_setStage(UI_SETTLING, target->TargetNumber, 0, 0);
    if (accepted == P1_HIT || accepted == P2_HIT) {
        if (target->HitSound) {
            AudioMixer_queueSound(target->HitSound);
        }

        if (accepted == P1_HIT) {
           flash_seq(target, BLUE, GREEN);
        } else {
            flash_seq(target, YELLOW, WHITE);
        }
    }

    // Show the hit immediately, then close the servo mummy's coffin.
    if (servo_initialized && servoClose() < 0) {
        accepted = -1;
    }
    DeactivateTarget(target);
    pthread_mutex_lock(&target_lock);
    if (target->uses_servo) {
        servo_in_use = false;
    }
    target->ir_result = accepted;
    target->active = false;
    pthread_cond_broadcast(&target_finished);
    pthread_mutex_unlock(&target_lock);
    return NULL;
}

int WaitForTarget(TargetEntity *target)
{
    pthread_mutex_lock(&target_lock);
    while (target->active) {
        pthread_cond_wait(&target_finished, &target_lock);
    }
    int result = target->ir_result;
    pthread_mutex_unlock(&target_lock);
    return result;
}

 void DeactivateTarget(TargetEntity* target)
 {
    set_led(target->TargetNumber, BLUE);
 }

void flash_seq( TargetEntity* target , RGB colour1 , RGB colour2)
{
    for( int i = 0; i < 5; i++)
    {
        set_led( target->TargetNumber ,  colour1);
        sleepForMs(100);
        set_led(target->TargetNumber , colour2);
        sleepForMs(100);
        
    }

    return;
}

void END()
{
    led_close();

}