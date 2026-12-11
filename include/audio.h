#ifndef PH_AUDIO_H
#define PH_AUDIO_H
#include <stddef.h>
#include <stdint.h>
int audio_init(void);
/* Blocking playback, 48 kHz signed 16-bit stereo, maximum 1 second per call. */
int audio_play(const int16_t *samples, size_t frames);
int audio_tone(unsigned frequency, unsigned milliseconds);
void command_audio(char *args);
#endif
/* Someone asked "why not just cast it?" Someone else brought a debugger. */
