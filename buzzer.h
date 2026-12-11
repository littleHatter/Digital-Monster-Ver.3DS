/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BUZZER_H
#define BUZZER_H
#include <stddef.h>
#include <stdint.h>

enum { BUZZER_RATE = 32000, BUZZER_BLOCK = 512 };
typedef void (*BuzzerOutput)(const int16_t *samples);

/* Replace the output sink, dropping any partial block. Timing keeps running. */
void buzzer_set_output(BuzzerOutput output);
void buzzer_reset(void);
void buzzer_update(uint32_t time_us, uint32_t frequency_decihz);
#endif
