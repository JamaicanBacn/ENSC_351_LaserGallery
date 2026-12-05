#ifndef GAME_MODES_H
#define GAME_MODES_H
#include <stdint.h>
#define GAME_MODE_COUNT 4

typedef struct {
    unsigned int window_ms, min_gap_ms, max_gap_ms;
    unsigned int order[6];
    int random_order;
} GameMode;

const GameMode *GameModes_get(unsigned int mode);
unsigned int GameModes_next(const GameMode *mode, unsigned int turn,
                            unsigned int previous, uint32_t *random_state);
unsigned int GameModes_gap(const GameMode *mode, uint32_t *random_state);
unsigned int GameModes_curseWindow(unsigned int streak);
unsigned int GameModes_curseGap(unsigned int streak, uint32_t *random_state);
unsigned int GameModes_speedPoints(uint64_t elapsed_us, unsigned int window_ms);
unsigned int GameModes_streakPoints(unsigned int *streak, int hit);
#endif
