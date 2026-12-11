/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "emulator.h"
#include "buzzer.h"
#include "battle.h"
#ifdef __3DS__
#include "wireless.h"
#endif
#include "core/tamalib.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern int thw_digi, cpu_kmask_fix;
static u12_t program[8192];
static uint32_t virtual_us;
static uint32_t rom_id;
uint8_t lcd[16][32];
uint8_t indicators[8];
static bool new_call;
static uint32_t lcd_changed;

static void *allocate(u32_t size) { return malloc(size); }
static void noop(void) {}
static bool_t logging(log_level_t level) { return level == LOG_ERROR; }
static void log_message(log_level_t level, char *format, ...)
{
    if (!logging(level)) return;
#ifdef __3DS__
    /* Keep firmware diagnostics off the controls screen. */
    (void)format;
    return;
#endif
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
}
static void wait_until(timestamp_t deadline) { virtual_us = deadline; }
static timestamp_t timestamp(void) { return virtual_us; }
static void pixel(u8_t x, u8_t y, bool_t value)
{
    if (x < 32 && y < 16) {
        uint8_t *dot = &lcd[15 - y][31 - x];
        if (*dot != (value != 0)) {
            *dot = value != 0;
            lcd_changed = virtual_us;
        }
    }
}
static void icon(u8_t index, bool_t value)
{
    if (index >= sizeof indicators) return;
    /* Call is the eighth LCD segment exposed by the Digimon panel. */
    if (index == 7 && value && !indicators[index]) new_call = true;
    indicators[index] = value != 0;
}
/* The reset divider selects 4096 Hz before the ROM writes BZ_FREQ. */
static uint32_t buzzer_frequency = 40960;
static bool_t buzzer_enabled;

static void frequency(u32_t value)
{
    buzzer_frequency = value;
    if (buzzer_enabled) buzzer_update(virtual_us, value);
}

static void play(bool_t enabled)
{
    if (enabled != buzzer_enabled) {
        buzzer_enabled = enabled;
        buzzer_update(virtual_us, enabled ? buzzer_frequency : 0);
    }
}
static int handler(void) { return 0; }

/* The ROM's original open-drain P20 port is wired to the virtual responder.
   The Paramix hook passes its emulated microsecond reference timestamp. */
int v1_link_in(u32_t time)
{
#ifdef __3DS__
    if (wireless_wire_enabled()) return wireless_line(time);
#endif
    return battle_line_low(time);
}
void v1_link_out(int low, u32_t time)
{
#ifdef __3DS__
    if (wireless_wire_enabled()) {
        wireless_edge(low != 0, time);
        return;
    }
#endif
    battle_edge(low != 0, time);
}

static hal_t hal = {
    .malloc = allocate, .free = free, .halt = noop,
    .is_log_enabled = logging, .log = log_message,
    .sleep_until = wait_until, .get_timestamp = timestamp,
    .update_screen = noop, .set_lcd_matrix = pixel, .set_lcd_icon = icon,
    .set_frequency = frequency, .play_frequency = play, .handler = handler
};

bool emulator_read_rom(const char *path, uint32_t *id, bool install, bool verify_id)
{
    static uint8_t bytes[sizeof program];
    FILE *rom = fopen(path, "rb");
    if (!rom) return false;
    size_t length = fread(bytes, 1, sizeof bytes, rom);
    bool valid = (length == 12288 || length == sizeof bytes) &&
        fgetc(rom) == EOF && !ferror(rom);
    fclose(rom);
    if (!valid) return false;

    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < length; i += 2) {
        if (bytes[i] > 15) return false;
        hash = (hash ^ bytes[i]) * 16777619u;
        hash = (hash ^ bytes[i + 1]) * 16777619u;
    }
    if (verify_id && hash != *id) return false;
    *id = hash;
    if (install) {
        memset(program, 0, sizeof program);
        for (size_t i = 0; i < length; i += 2)
            program[i / 2] = (u12_t)(bytes[i] << 8 | bytes[i + 1]);
        rom_id = hash;
    }
    return true;
}

bool emulator_init(void)
{
    thw_digi = 1;
    cpu_kmask_fix = 1;
    tamalib_register_hal(&hal);
    return tamalib_init(program, NULL, 1000000) == 0;
}

bool emulator_open(const char *path)
{
    uint32_t id;
    return emulator_read_rom(path, &id, true, false) && emulator_init();
}

bool emulator_take_call_edge(void)
{
    bool raised = new_call;
    new_call = false;
    return raised;
}

/* Original toy firmware menu and battle state. The wire responder is
   independent of these addresses. */
unsigned emulator_battle_step(void)
{
    return cpu_v1_peek(9) == 5 ? cpu_v1_peek(10) : 0;
}

bool emulator_battle_ready(void) { return emulator_battle_step() == 2; }
unsigned emulator_battle_result(void) { return cpu_v1_peek(0x79); }

bool emulator_training_gauge(void)
{
    /* The timing-sensitive power gauge in the verified Japanese Ver. 2 ROM. */
    return rom_id == 0x55df2a89 && cpu_v1_peek(9) == 4 && cpu_v1_peek(10) == 2;
}

bool emulator_lcd_settled(void)
{
    return virtual_us - lcd_changed >= 1000;
}

bool emulator_training_full(void)
{
    if (!emulator_lcd_settled()) return false;
    for (unsigned y = 12; y <= 13; ++y)
        for (unsigned x = 0; x < 32; ++x)
            if (lcd[y][x] != (x & 1)) return false;
    return true;
}

uint32_t emulator_time(void) { return virtual_us; }

bool emulator_run_until(uint32_t elapsed_us)
{
    /* Unsigned subtraction handles the virtual microsecond counter wrapping. */
    while ((int32_t)(elapsed_us - virtual_us) > 0) {
        if (cpu_step()) return false;
    }
    buzzer_update(virtual_us, buzzer_enabled ? buzzer_frequency : 0);
    return true;
}

void emulator_buttons(unsigned held)
{
    thw_set_button(BTN_LEFT, held & 4 ? BTN_STATE_PRESSED : BTN_STATE_RELEASED);
    thw_set_button(BTN_MIDDLE, held & 2 ? BTN_STATE_PRESSED : BTN_STATE_RELEASED);
    thw_set_button(BTN_RIGHT, held & 1 ? BTN_STATE_PRESSED : BTN_STATE_RELEASED);
}


uint32_t emulator_snapshot(uint8_t *data) { return cpu_v1_save(data); }
uint32_t emulator_rom_id(void) { return rom_id; }

void emulator_restore(const uint8_t *data)
{
    virtual_us = lcd_changed = 0;
    battle_clear();
    buzzer_reset();
    cpu_v1_load(data);
    new_call = false; /* A restored indicator is the slot’s existing state. */
    buzzer_update(0, buzzer_enabled ? buzzer_frequency : 0);
}
