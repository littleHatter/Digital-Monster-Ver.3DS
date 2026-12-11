/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef ROMS_H
#define ROMS_H
#include <stdbool.h>
#include <stdint.h>

enum { ROM_COUNT = 9 };
unsigned roms_scan(const char *directory);
bool roms_open(unsigned index);
bool roms_open_id(uint32_t id);
#endif
