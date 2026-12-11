/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef UI_H
#define UI_H
#include <stdbool.h>
#include <stdint.h>
#include "appearance.h"
#include "slots.h"
enum { UI_A, UI_B, UI_C, UI_SAVE, UI_CUSTOMIZE, UI_SLOWER, UI_FASTER, UI_FILE_1 };
enum { SPEED_COUNT = 6 };
enum {
    UI_BACK = UI_FILE_1 + SLOT_COUNT, UI_BACKGROUND_PREV, UI_BACKGROUND_NEXT,
    UI_FRAME_PREV, UI_FRAME_NEXT, UI_BRICKS_PREV, UI_BRICKS_NEXT,
    UI_RESET, UI_MUSIC_OFF, UI_MUSIC_CITY, UI_MUSIC_GEAR, UI_MUSIC_BEET, UI_PAGE_SWAP
};
typedef enum {
    UI_SAVED, UI_SAVE_FAILED, UI_LOAD_FAILED, UI_BACKUP, UI_ROM_ERROR, UI_LATER,
    UI_AUDIO_ERROR, UI_STOPPED, UI_SAVE_ROM_MISSING, UI_ROM_LOAD_FAILED, UI_MUSIC_ERROR,
    UI_WIRELESS_ROLE, UI_WIRELESS_WAIT, UI_WIRELESS_LINK, UI_WIRELESS_ERROR, UI_ONLINE_MENU, UI_ONLINE_INVALID, UI_NO_NOTICE
} Notice;
int ui_hit(unsigned x, unsigned y, unsigned active, bool second_page, unsigned frame,
           bool custom, unsigned music_mask);
enum { UI_ROSTER_PREV = -2, UI_ROSTER_NEXT = -3, UI_ROSTER_EXIT = -4, UI_ROSTER_WIRELESS = -5 };
enum { UI_WIRELESS_HOST, UI_WIRELESS_JOIN, UI_WIRELESS_BACK, UI_WIRELESS_ONLINE };
enum { UI_ONLINE_CREATE, UI_ONLINE_ENTER, UI_ONLINE_BACK };
int ui_online_hit(unsigned x, unsigned y);
int ui_wireless_hit(unsigned x, unsigned y, bool choosing_role);
int ui_roster_hit(unsigned x, unsigned y, unsigned page, unsigned progress);
int ui_version_hit(unsigned x, unsigned y, unsigned available);
void ui_dirty_span(unsigned *offset, unsigned *bytes);
bool ui_draw(uint8_t *framebuffer, unsigned active, bool second_page, unsigned speed_index, int pressed, Notice notice, int versions, Appearance appearance, bool custom, unsigned countdown,
             unsigned music_mask, int roster_page, unsigned progress, const char *code, bool force);
#endif
