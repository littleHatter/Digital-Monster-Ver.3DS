/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef EMULATOR_H
#define EMULATOR_H
#include <stdbool.h>
#include <stdint.h>

extern uint8_t lcd[16][32];
extern uint8_t indicators[8];

bool emulator_init(void);
bool emulator_read_rom(const char *path, uint32_t *id, bool install, bool verify_id);
bool emulator_open(const char *path);
uint32_t emulator_time(void);
bool emulator_battle_ready(void);
unsigned emulator_battle_step(void);
unsigned emulator_battle_result(void);
bool emulator_take_call_edge(void);
bool emulator_training_gauge(void);
bool emulator_training_full(void);
bool emulator_lcd_settled(void);
bool emulator_run_until(uint32_t elapsed_us);
void emulator_buttons(unsigned held);
enum { EMULATOR_STATE_CAPACITY = 8192 };
uint32_t emulator_snapshot(uint8_t *data);
void emulator_restore(const uint8_t *data);
uint32_t emulator_rom_id(void);
#endif
