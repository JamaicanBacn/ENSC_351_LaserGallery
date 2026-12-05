#include "GameModes.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(GameModes_get(0) == NULL && GameModes_get(5) == NULL);
    for (unsigned int i = 1; i <= GAME_MODE_COUNT; i++) {
        const GameMode *mode = GameModes_get(i);
        assert(mode && mode->window_ms >= 1000 && mode->min_gap_ms <= mode->max_gap_ms);
        unsigned int prev = 6;
        uint32_t seed = 1234;
        for (unsigned int turn = 0; turn < 1000; turn++) {
            unsigned int target = GameModes_next(mode, turn, prev, &seed);
            assert(target < 6 && target != prev);
            unsigned int gap = GameModes_gap(mode, &seed);
            assert(gap >= mode->min_gap_ms && gap <= mode->max_gap_ms);
            prev = target;
        }
    }
    assert(GameModes_get(3)->window_ms == 2000 && GameModes_get(4)->window_ms == 1000);
    assert(GameModes_speedPoints(0, 4000) == 200);
    assert(GameModes_speedPoints(1000000, 4000) > GameModes_speedPoints(3000000, 4000));
    assert(GameModes_speedPoints(4000000, 4000) == 10);
    assert(GameModes_speedPoints(2000000, 4000) == 57);
    assert(GameModes_speedPoints(3000000, 4000) < 25);
    assert(GameModes_curseWindow(0) == 2000 && GameModes_curseWindow(10) == 5000);
    uint32_t initial_seed = 42;
    for (unsigned int level = 0; level < 10; ++level) {
        uint32_t a = initial_seed, b = initial_seed;
        assert(GameModes_curseWindow(level + 1) > GameModes_curseWindow(level));
        assert(GameModes_curseGap(level + 1, &a) < GameModes_curseGap(level, &b));
    }
    unsigned int streak = 0;
    for (unsigned int expected = 10; expected <= 50; expected += 10)
        assert(GameModes_streakPoints(&streak, 1) == expected);
    assert(GameModes_streakPoints(&streak, 1) == 50 && streak == 6);
    assert(GameModes_streakPoints(&streak, 0) == 0);
    assert(GameModes_streakPoints(&streak, 1) == 10);
    puts("Four mode schedules, speed scoring and streak reset passed");
}
