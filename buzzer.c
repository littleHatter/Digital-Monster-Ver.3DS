/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "buzzer.h"

static BuzzerOutput sink;
static uint32_t previous_us, fraction, frequency, phase, phase_step;
static size_t used;
static int16_t block[BUZZER_BLOCK];

void buzzer_set_output(BuzzerOutput output)
{
    sink = output;
    used = 0;
}

void buzzer_reset(void)
{
    previous_us = fraction = frequency = phase = phase_step = 0;
    used = 0;
}

void buzzer_update(uint32_t time_us, uint32_t frequency_decihz)
{
    /* 32 kHz is exactly 4/125 samples per microsecond. Carry the remainder
       between updates, including across a wrap of the emulator timestamp. */
    uint32_t elapsed = time_us - previous_us;
    previous_us = time_us;
    uint32_t scaled = (elapsed % 125) * 4 + fraction;
    uint32_t samples = elapsed / 125 * 4 + scaled / 125;
    fraction = scaled % 125;

    if (sink) {
        for (uint32_t i = 0; i < samples; ++i) {
            block[used++] = !phase_step ? 0 : (phase >> 31 ? -5000 : 5000);
            phase += phase_step;
            if (used == BUZZER_BLOCK) {
                sink(block);
                used = 0;
            }
        }
    }
    if (frequency_decihz != frequency) {
        if (!frequency) phase = 0;
        frequency = frequency_decihz;
        phase_step = ((uint64_t)frequency << 32) / (BUZZER_RATE * 10);
    }
}
