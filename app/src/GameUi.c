#include "GameUi.h"

#include <arpa/inet.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { UI_UDP_PORT = 12345 };

static int ui_socket = -1;
static atomic_bool end_requested;
static pthread_mutex_t ui_lock = PTHREAD_MUTEX_INITIALIZER;
static struct {
    GameUiStage stage;
    unsigned int target;
    uint64_t deadline_ns;
    uint64_t round_deadline_ns;
    unsigned int window_ms;
    uint64_t player1;
    uint64_t player2;
    unsigned int hit_targets;
    unsigned int hit_counts[6];
    unsigned int streak;
    int volume;
} state = {.volume = -1};

int GameUi_launch(void)
{
    char directory[PATH_MAX];
    ssize_t count = readlink("/proc/self/exe", directory, sizeof directory - 1);
    if (count < 0) {
        perror("Find staged Laser Gallery");
        return EXIT_FAILURE;
    }
    if ((size_t)count == sizeof directory - 1) {
        fputs("The staged Laser Gallery path is too long.\n", stderr);
        return EXIT_FAILURE;
    }
    directory[count] = '\0';
    *strrchr(directory, '/') = '\0';
    if (chdir(directory) < 0) {
        perror(directory);
        return EXIT_FAILURE;
    }

    execl("./SetUps/Scoreboard.sh", "Scoreboard.sh", (char *)NULL);
    perror("Launch SetUps/Scoreboard.sh from the staged game directory");
    return EXIT_FAILURE;
}

// The caller holds ui_lock while formatting and sending a complete snapshot.
static void publish_state(void)
{
    static const char *const stages[] = {
        [UI_PREPARING] = "preparing",
        [UI_ACTIVATING] = "activating",
        [UI_ACTIVE] = "active",
        [UI_SETTLING] = "settling",
        [UI_GAP] = "gap",
        [UI_FINISHING] = "finishing"
    };
    char packet[320];
    int length = snprintf(packet, sizeof packet,
        "{\"pid\":%ld,\"stage\":\"%s\",\"target\":%u,"
        "\"deadline_ns\":%" PRIu64 ",\"window_ms\":%u,"
        "\"player1\":\"%" PRIu64 "\",\"player2\":\"%" PRIu64 "\","
        "\"volume\":%d,\"hit_targets\":%u,\"round_deadline_ns\":%" PRIu64 ","
        "\"hit_counts\":[%u,%u,%u,%u,%u,%u],\"streak\":%u}",
        (long)getpid(), stages[state.stage], state.target + 1, state.deadline_ns,
        state.window_ms, state.player1, state.player2, state.volume, state.hit_targets, state.round_deadline_ns,
        state.hit_counts[0], state.hit_counts[1], state.hit_counts[2],
        state.hit_counts[3], state.hit_counts[4], state.hit_counts[5], state.streak);
    if (length > 0 && (size_t)length < sizeof packet) {
        // A missing touchscreen server is normal for a headless round.
        send(ui_socket, packet, (size_t)length, 0);
    }
}

void GameUi_setStage(GameUiStage stage, unsigned int target,
                     uint64_t deadline_ns, unsigned int window_ms)
{
    if (ui_socket < 0) {
        return;
    }
    pthread_mutex_lock(&ui_lock);
    state.stage = stage;
    state.target = target;
    state.deadline_ns = deadline_ns;
    state.window_ms = window_ms;
    publish_state();
    pthread_mutex_unlock(&ui_lock);
}

void GameUi_recordHit(unsigned int target, uint64_t player1, uint64_t player2)
{
    if (ui_socket < 0) {
        return;
    }
    pthread_mutex_lock(&ui_lock);
    state.player1 = player1;
    state.player2 = player2;
    state.hit_targets |= 1U << target;
    if (target < 6) ++state.hit_counts[target];
    publish_state();
    pthread_mutex_unlock(&ui_lock);
}

void GameUi_setStreak(unsigned int streak)
{
    if (ui_socket < 0) return;
    pthread_mutex_lock(&ui_lock);
    state.streak = streak;
    publish_state();
    pthread_mutex_unlock(&ui_lock);
}

void GameUi_setRoundDeadline(uint64_t deadline_ns)
{
    if (ui_socket < 0) return;
    pthread_mutex_lock(&ui_lock);
    state.round_deadline_ns = deadline_ns;
    publish_state();
    pthread_mutex_unlock(&ui_lock);
}

void GameUi_setVolume(int volume)
{
    if (ui_socket < 0) {
        return;
    }
    pthread_mutex_lock(&ui_lock);
    if (volume != state.volume) {
        state.volume = volume;
        publish_state();
    }
    pthread_mutex_unlock(&ui_lock);
}

bool GameUi_endRequested(void)
{
    if (ui_socket >= 0 && !atomic_load(&end_requested)) {
        char command[4];
        ssize_t length = recv(ui_socket, command, sizeof command, 0);
        if (length == 3 && memcmp(command, "end", 3) == 0) {
            atomic_store(&end_requested, true);
        }
    }
    return atomic_load(&end_requested);
}

bool GameUi_skipCelebration(void)
{
    if (ui_socket < 0) return false;
    char command[16];
    ssize_t length;
    while ((length = recv(ui_socket, command, sizeof command, 0)) > 0) {
        if (length == 4 && memcmp(command, "skip", 4) == 0) return true;
    }
    return false;
}

int GameUi_runRound(int (*play)(void))
{
    const struct sockaddr_in server = {
        .sin_family = AF_INET,
        .sin_port = htons(UI_UDP_PORT),
        .sin_addr.s_addr = htonl(INADDR_LOOPBACK)
    };
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd >= 0 && connect(fd, (const struct sockaddr *)&server, sizeof server) == 0) {
        ui_socket = fd;
    } else {
        perror("Touchscreen control socket");
        if (fd >= 0) {
            close(fd);
        }
    }

    memset(&state, 0, sizeof state);
    state.volume = -1;
    atomic_store(&end_requested, false);
    GameUi_setStage(UI_PREPARING, 0, 0, 0);
    int result = play();
    if (ui_socket >= 0) {
        close(ui_socket);
        ui_socket = -1;
    }
    return result;
}
