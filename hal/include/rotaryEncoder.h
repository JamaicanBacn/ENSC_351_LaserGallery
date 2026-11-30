#ifndef LASER_GALLERY_ROTARY_ENCODER_H
#define LASER_GALLERY_ROTARY_ENCODER_H

// Report each full detent as +1 clockwise or -1 counterclockwise.
// Returns -1 with errno on failure. The callback runs on the encoder thread.
int RotaryEncoder_start(const char *chip_path, unsigned int clock_offset,
                        unsigned int data_offset, void (*on_step)(int));
void RotaryEncoder_stop(void);

#endif
