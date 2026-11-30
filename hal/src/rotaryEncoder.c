#include "rotaryEncoder.h"

#include <errno.h>
#include <gpiod.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdio.h>

enum { DATA_BIT = 1, CLOCK_BIT = 2, FULL_STEP = 4, EDGE_BATCH_SIZE = 32 };

static struct {
    struct gpiod_line_request *request;
    struct gpiod_edge_event_buffer *events;
    unsigned int clock_offset;
    unsigned int initial_state;
    void (*on_step)(int);
    pthread_t thread;
    atomic_bool stopping;
} encoder;

static struct gpiod_line_request *request_inputs(const char *chip_path,
                                                const unsigned int offsets[2])
{
    struct gpiod_chip *chip = gpiod_chip_open(chip_path);
    if (!chip) {
        return NULL;
    }

    struct gpiod_line_settings *settings = gpiod_line_settings_new();
    struct gpiod_line_config *config = gpiod_line_config_new();
    struct gpiod_line_request *request = NULL;
    if (settings && config &&
        gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_INPUT) == 0 &&
        gpiod_line_settings_set_bias(settings, GPIOD_LINE_BIAS_PULL_UP) == 0 &&
        gpiod_line_settings_set_edge_detection(settings, GPIOD_LINE_EDGE_BOTH) == 0 &&
        gpiod_line_config_add_line_settings(config, offsets, 2, settings) == 0) {
        request = gpiod_chip_request_lines(chip, NULL, config);
    }

    int error = errno;
    gpiod_line_config_free(config);
    gpiod_line_settings_free(settings);
    gpiod_chip_close(chip);
    errno = error;
    return request;
}

static void *read_encoder(void *arg)
{
    (void)arg;
    // Clockwise from idle high/high is 3 -> 1 -> 0 -> 2 -> 3.
    static const int transitions[4][4] = {
        { 0, -1,  1,  0},
        { 1,  0,  0, -1},
        {-1,  0,  0,  1},
        { 0,  1, -1,  0}
    };
    unsigned int state = encoder.initial_state;
    unsigned int known_lines = CLOCK_BIT | DATA_BIT;
    unsigned long sequence = 0;
    int steps = 0;

    while (!atomic_load(&encoder.stopping)) {
        int ready = gpiod_line_request_wait_edge_events(encoder.request, 100000000);
        if (ready == 0 || (ready < 0 && errno == EINTR)) {
            continue;
        }
        if (ready < 0) {
            perror("Rotary encoder wait");
            break;
        }

        int count = gpiod_line_request_read_edge_events(encoder.request, encoder.events,
                                                        EDGE_BATCH_SIZE);
        if (count < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("Rotary encoder read");
            break;
        }

        for (int i = 0; i < count; ++i) {
            struct gpiod_edge_event *event = gpiod_edge_event_buffer_get_event(encoder.events, i);
            unsigned long event_sequence = gpiod_edge_event_get_global_seqno(event);
            if (event_sequence != sequence + 1) {
                // Relearn both levels after losing events, so a partial turn can't change volume.
                known_lines = 0;
                steps = 0;
            }
            sequence = event_sequence;

            unsigned int bit = gpiod_edge_event_get_line_offset(event) == encoder.clock_offset
                ? CLOCK_BIT : DATA_BIT;
            unsigned int next = gpiod_edge_event_get_event_type(event) == GPIOD_EDGE_EVENT_RISING_EDGE
                ? state | bit : state & ~bit;
            if (known_lines == (CLOCK_BIT | DATA_BIT)) {
                steps += transitions[state][next];
                if (steps == FULL_STEP || steps == -FULL_STEP) {
                    encoder.on_step(steps / FULL_STEP);
                    steps = 0;
                }
            }
            known_lines |= bit;
            state = next;
        }
    }
    return NULL;
}

int RotaryEncoder_start(const char *chip_path, unsigned int clock_offset,
                        unsigned int data_offset, void (*on_step)(int))
{
    if (encoder.request) {
        errno = EBUSY;
        return -1;
    }

    const unsigned int offsets[] = {clock_offset, data_offset};
    encoder.request = request_inputs(chip_path, offsets);
    if (!encoder.request) {
        return -1;
    }

    enum gpiod_line_value levels[2];
    encoder.events = gpiod_edge_event_buffer_new(EDGE_BATCH_SIZE);
    if (!encoder.events || gpiod_line_request_get_values(encoder.request, levels) < 0) {
        goto failed;
    }
    encoder.initial_state = ((unsigned int)levels[0] << 1) | (unsigned int)levels[1];
    encoder.clock_offset = clock_offset;
    encoder.on_step = on_step;
    atomic_store(&encoder.stopping, false);

    int error = pthread_create(&encoder.thread, NULL, read_encoder, NULL);
    if (error == 0) {
        return 0;
    }
    errno = error;

failed:
    error = errno;
    gpiod_edge_event_buffer_free(encoder.events);
    gpiod_line_request_release(encoder.request);
    encoder.request = NULL;
    errno = error;
    return -1;
}

void RotaryEncoder_stop(void)
{
    if (!encoder.request) {
        return;
    }
    atomic_store(&encoder.stopping, true);
    pthread_join(encoder.thread, NULL);
    gpiod_edge_event_buffer_free(encoder.events);
    gpiod_line_request_release(encoder.request);
    encoder.request = NULL;
}
