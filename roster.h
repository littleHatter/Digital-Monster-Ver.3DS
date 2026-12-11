/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ROSTER_H
#define ROSTER_H
#include <stdbool.h>

enum { ROSTER_PAGES = 6, ROSTER_SIZE = 13 };
extern unsigned roster_progress[ROSTER_PAGES];
void roster_load(const char *directory);
bool roster_win(unsigned page, unsigned opponent);
#endif
