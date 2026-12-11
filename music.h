/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MUSIC_H
#define MUSIC_H
#include <stdbool.h>

enum { MUSIC_BATTLE_CHILD = 4, MUSIC_BATTLE_ADULT, MUSIC_BATTLE_PERFECT, MUSIC_BATTLE_BONUS, MUSIC_BATTLE_WIRELESS };

unsigned music_scan(const char *directory);
bool music_init(void);
bool music_select(unsigned index);
void music_update(void);
void music_exit(void);
#endif
