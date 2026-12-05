#include "GameModes.h"
#include <stddef.h>

/* Target numbers here are zero-based; each mode becomes progressively faster. */
static const GameMode modes[] = {
    /* Quick Draw: score depends on hit latency. */
    {4000, 1000, 2000, {0,1,2,3,4,5}, 1},
    /* Curse Streak: build a shared combo; a miss resets it. */
    {2000, 1800, 2300, {0,1,2,3,4,5}, 1},
    /* These two preserve the original Tomb Chaos and Pharaoh's Fury timing. */
    {2000,  700, 1500, {0,1,2,3,4,5}, 1},
    {1000,  250,  700, {0,1,2,3,4,5}, 1}
};

static uint32_t next_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}
const GameMode *GameModes_get(unsigned int mode)
{
    return mode >= 1 && mode <= GAME_MODE_COUNT ? &modes[mode - 1] : NULL;
}
unsigned int GameModes_next(const GameMode *mode, unsigned int turn,
                            unsigned int previous, uint32_t *state)
{
    if (!mode->random_order) return mode->order[turn % 6];
    /* No immediate repeats: five choices after the first target. */
    if (previous >= 6) return next_random(state) % 6;
    unsigned int target = next_random(state) % 5;
    return target >= previous ? target + 1 : target;
}
unsigned int GameModes_gap(const GameMode *mode, uint32_t *state)
{
    return mode->min_gap_ms + next_random(state) % (mode->max_gap_ms - mode->min_gap_ms + 1);
}

/* Curse Streak speeds up between targets, while red windows grow with streak. */
unsigned int GameModes_curseWindow(unsigned int streak)
{
    unsigned int level = streak < 10 ? streak : 10;
    return 2000 + level * 300;  /* 2 to 5 seconds */
}
unsigned int GameModes_curseGap(unsigned int streak, uint32_t *state)
{
    unsigned int level = streak < 10 ? streak : 10;
    unsigned int minimum = 1800 - level * 160; /* 1.8 down to 0.2 seconds */
    unsigned int spread = 500 - level * 30;     /* upper bound also decreases */
    return minimum + next_random(state) % (spread + 1);
}
/* Quick Draw rewards early shots sharply: 200 immediately, 57 halfway, 10 at expiry. */
unsigned int GameModes_speedPoints(uint64_t elapsed_us, unsigned int window_ms)
{
    uint64_t window_us = (uint64_t)window_ms * 1000;
    if (!window_us || elapsed_us >= window_us) return 10;
    uint64_t remaining_per_mille = (window_us - elapsed_us) * 1000 / window_us;
    return 10 + (unsigned int)(190 * remaining_per_mille * remaining_per_mille / 1000000);
}
/* Points cap at 50, while the streak continues to grow for difficulty. */
unsigned int GameModes_streakPoints(unsigned int *streak, int hit)
{
    if (!hit) { *streak = 0; return 0; }
    if (*streak < 100000) ++*streak;
    return (*streak < 5 ? *streak : 5) * 10;
}
