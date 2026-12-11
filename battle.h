/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BATTLE_H
#define BATTLE_H
#include <stdbool.h>
#include <stdint.h>

void battle_clear(void);
void battle_capture(void);
uint8_t battle_captured_opening(void);
void battle_choose(unsigned slot, unsigned boost);
bool battle_connected(void);
void battle_edge(bool low, uint32_t now);
bool battle_line_low(uint32_t now);
#endif
