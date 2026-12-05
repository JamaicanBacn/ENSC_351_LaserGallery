#define _POSIX_C_SOURCE 200809L
#include "Target.h"
#include "GameUi.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>

static int was_red, flashed, close_after_flash;
static uint64_t red_ns, flash_ns;
static uint64_t now_ns(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ULL + (uint64_t)t.tv_nsec;
}
void set_led(int ring, RGB color) {
    (void)ring;
    if (color.R == 255 && color.G == 0 && color.B == 0) { was_red = 1; red_ns = now_ns(); }
    else if (was_red && !flashed) { flashed = 1; flash_ns = now_ns(); }
}
void led_close(void) {}
int servoInit(void) { return 0; }
int servoOpen(void) { return 0; }
int servoClose(void) { close_after_flash = flashed; return 0; }
int ir_receiver_prepare(IRReceiver *rec) { (void)rec; return 0; }
int read_IR_REC(IRReceiver *rec, uint64_t activated_ns, uint64_t deadline_ns, uint64_t *hit) {
    (void)rec; (void)deadline_ns; *hit = activated_ns + 1000; return P1_HIT;
}
void AudioMixer_queueSound(wavedata_t *sound) { (void)sound; }
void GameUi_setStage(GameUiStage stage, unsigned int target, uint64_t deadline, unsigned int window) {
    (void)stage; (void)target; (void)deadline; (void)window;
}
void GameUi_recordHit(unsigned int target, uint64_t p1, uint64_t p2) { (void)target; (void)p1; (void)p2; }
void GameUi_setStreak(unsigned int streak) { (void)streak; }
bool GameUi_endRequested(void) { return false; }

int main(void) {
    TargetEntity target = {0}; IRReceiver rec = {0}; LED led = {.RING_NUMBER = 2};
    Target_setScoringMode(1);
    EntityInit(&target, &rec, &led, NULL, NULL);
    assert(ServoActivateTarget(&target, 4000, 50) == 0);
    assert(WaitForTarget(&target) == P1_HIT);
    assert(was_red && flashed && close_after_flash);
    assert(flash_ns - red_ns < 300000000ULL);
    puts("Servo target flashes immediately before closing");
}
