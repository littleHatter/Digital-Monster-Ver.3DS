/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SLOTS_H
#define SLOTS_H
#include <stdbool.h>
#include "appearance.h"

enum { SLOTS_PER_PAGE = 5, SLOT_COUNT = 2 * SLOTS_PER_PAGE };
typedef enum { SLOT_EMPTY, SLOT_LOADED, SLOT_BACKUP, SLOT_ERROR, SLOT_ROM_MISSING } SlotResult;

void slots_init(const char *directory);
unsigned slot_last_opened(void);
void slot_remember(unsigned slot);
SlotResult slot_load(unsigned slot, Appearance *appearance);
void slot_start_fresh(void);
bool slot_save(unsigned slot, Appearance appearance, bool replace_rom);
#endif
