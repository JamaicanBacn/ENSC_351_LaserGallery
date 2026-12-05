#ifndef LASER_GALLERY_GAME_UI_H
#define LASER_GALLERY_GAME_UI_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    UI_PREPARING,
    UI_ACTIVATING,
    UI_ACTIVE,
    UI_SETTLING,
    UI_GAP,
    UI_FINISHING
} GameUiStage;

// Open the staged kiosk from the directory containing the executable.
int GameUi_launch(void);

// Run a hardware round and connect it to the local touchscreen server.
int GameUi_runRound(int (*play)(void));

// Target numbers are zero-based. Untimed stages use a zero deadline and window.
void GameUi_setStage(GameUiStage stage, unsigned int target,
                     uint64_t deadline_ns, unsigned int window_ms);
void GameUi_recordHit(unsigned int target, uint64_t player1, uint64_t player2);
void GameUi_setVolume(int volume);
void GameUi_setRoundDeadline(uint64_t deadline_ns);
void GameUi_setStreak(unsigned int streak);
bool GameUi_endRequested(void);
// During the celebration, let the touchscreen stop it for replay or menu.
bool GameUi_skipCelebration(void);

#endif
