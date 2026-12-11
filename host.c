/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "emulator.h"
#include "core/cpu.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    if (argc != 2 || !emulator_open(argv[1])) {
        fputs("Expected a 16 KiB Digimon Ver. 2J ROM.\n", stderr);
        return 1;
    }
    unsigned time, buttons;
    while (scanf("%u %u", &time, &buttons) == 2) {
        if (!emulator_run_until(time)) return 1;
        emulator_buttons(buttons);
        state_t *state = cpu_get_state();
        printf("%u %04x %x %x ", time, *state->pc, *state->a, *state->b);
        for (unsigned i = 0x1a; i < 0x20; ++i) printf("%x", GET_RAM_MEMORY(state->memory, i));
        printf(" %x%x ", GET_RAM_MEMORY(state->memory, 9), GET_RAM_MEMORY(state->memory, 10));
        for (unsigned i = 0; i < 8; ++i) printf("%u", indicators[i]);
        putchar(' ');
        for (unsigned y = 0; y < 16; ++y)
            for (unsigned x = 0; x < 32; ++x) printf("%u", lcd[y][x]);
        putchar('\n');
    }
    return 0;
}
