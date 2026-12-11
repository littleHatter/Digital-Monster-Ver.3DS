/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "emulator.h"
#include "battle.h"
#include "challenge.h"
#include "wireless.h"
#include "roster.h"
#include "audio_3ds.h"
#include "music.h"
#include "slots.h"
#include "roms.h"
#include "ui.h"
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "top_art.h"

enum { LCD_X = 25, LCD_Y = 36, LCD_SCALE = 11 };

typedef struct {
    uint8_t *address;
    unsigned background;
    uint8_t pixels[16][32], icons[8];
    bool valid;
} TopBuffer;

static void draw_top(unsigned background, bool force)
{
    static TopBuffer buffers[2];
    static TopBuffer *shown;
    static int depth;
    float slider = osGet3DSliderState();
    int next_depth = slider > 0.0f ? 1 + (int)(slider * 2.0f) : 0;
    if (next_depth != depth) {
        depth = next_depth;
        gfxSet3D(depth != 0);
        force = true;
    }
    if (force) {
        for (unsigned i = 0; i < 2; ++i) buffers[i].valid = false;
    } else if (shown && shown->background == background &&
               (!emulator_lcd_settled() ||
                (!memcmp(shown->pixels, lcd, sizeof lcd) &&
                 !memcmp(shown->icons, indicators, sizeof indicators)))) {
        return;
    }

    uint16_t height;
    uint8_t *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &height, NULL);
    uint8_t *right = depth ? gfxGetFramebuffer(GFX_TOP, GFX_RIGHT, NULL, NULL) : NULL;
    TopBuffer *back = !buffers[0].address || buffers[0].address == fb ? &buffers[0] : &buffers[1];
    bool full = !back->valid || back->address != fb || back->background != background;
    const uint8_t *base = backgrounds_bgr[background];
    bool columns[400];
    memset(columns, full ? 1 : 0, sizeof columns);
    if (!full) {
        for (unsigned i = 0; i < sizeof indicators; ++i) {
            unsigned art = background * sizeof indicators + i;
            if (back->icons[i] != indicators[i])
                memset(columns + icon_art[art].x, 1, icon_art[art].width);
        }
        for (unsigned col = 0; col < 32; ++col)
            for (unsigned row = 0; row < 16; ++row)
                if (back->pixels[row][col] != lcd[row][col]) {
                    memset(columns + LCD_X + col * LCD_SCALE, 1, LCD_SCALE);
                    break;
                }
    }

    unsigned first = 400, last = 0;
    for (unsigned x = 0; x < 400; ++x) {
        if (!columns[x]) continue;
        if (first == 400) first = x;
        last = x + 1;
        uint8_t *column = fb + 3 * x * height;
        uint8_t *right_column = right ? right + 3 * x * height : NULL;
        if (right_column) {
            /* Uncrossed disparity puts artwork behind the LCD plane.
               Extend the edge columns to cover the full viewport. */
            unsigned left_source = x + depth < 400 ? x + depth : 399;
            unsigned right_source = x >= (unsigned)depth ? x - depth : 0;
            memcpy(column, base + 3 * left_source * height, 3 * height);
            memcpy(right_column, base + 3 * right_source * height, 3 * height);
        } else {
            memcpy(column, base + 3 * x * height, 3 * height);
        }
        for (unsigned i = 0; i < sizeof indicators; ++i) {
            if (!indicators[i]) continue;
            unsigned art = background * sizeof indicators + i;
            unsigned offset = x - icon_art[art].x;
            if (offset >= icon_art[art].width) continue;
            unsigned rows = icon_art[art].height;
            unsigned start = 3 * (height - icon_art[art].y - rows);
            if (!right_column) {
                memcpy(column + start, icon_art[art].bgr + 3 * offset * rows, 3 * rows);
                continue;
            }
            const uint8_t *icon = stereo_icons[i] + 4 * offset * rows;
            for (unsigned row = 0; row < rows; ++row, icon += 4) {
                unsigned alpha = icon[3];
                if (!alpha) continue;
                for (unsigned channel = 0; channel < 3; ++channel) {
                    unsigned dest = start + 3 * row + channel;
                    unsigned foreground = icon[channel] * alpha + 127;
                    column[dest] = (foreground + column[dest] * (255 - alpha)) / 255;
                    right_column[dest] = (foreground + right_column[dest] * (255 - alpha)) / 255;
                }
            }
        }
        if (x < LCD_X || x >= LCD_X + 32 * LCD_SCALE) continue;
        unsigned col = (x - LCD_X) / LCD_SCALE;
        for (unsigned row = 0; row < 16; ++row) {
            if (!lcd[row][col]) continue;
            unsigned bottom = LCD_Y + (row + 1) * LCD_SCALE;
            memset(column + 3 * (height - bottom), 0, 3 * LCD_SCALE);
            if (right_column) memset(right_column + 3 * (height - bottom), 0, 3 * LCD_SCALE);
        }
    }
    back->address = fb;
    back->background = background;
    back->valid = true;
    memcpy(back->pixels, lcd, sizeof lcd);
    memcpy(back->icons, indicators, sizeof indicators);
    if (first < last) {
        unsigned start = 3 * height * first;
        unsigned bytes = 3 * height * (last - first);
        GSPGPU_FlushDataCache(fb + start, bytes);
        if (right) GSPGPU_FlushDataCache(right + start, bytes);
    }
    gfxScreenSwapBuffers(GFX_TOP, right != NULL);
    shown = back;
}

static const unsigned speeds[SPEED_COUNT] = {1, 2, 5, 10, 25, 60};
static unsigned active_slot, speed_index, available_roms;
static bool second_file_page;
static bool choosing_version, customising, replacing_slot, missing_slot_rom;
static Appearance appearance;
static unsigned music_mask;
static bool training_present;
static uint64_t reset_hold;
static bool online_menu, code_battle;
static char online_code[CHALLENGE_LENGTH + 1];
static bool wireless_role, wireless_session, wireless_hosting, wireless_music;
static int wireless_request = -1;
static WirelessStatus wireless_status;
static bool choosing_opponent, battle_pending, battle_active, battle_music, battle_result_seen;
static unsigned roster_page, opponent;
static uint32_t battle_started;
static const unsigned opponent_slots[ROSTER_SIZE] = {
    3, 4, 11, 5, 6, 7, 8, 9, 10, 12, 13, 14, 12
};

/* Bound fast-forward work per iteration so input and display stay responsive
   even if the console cannot sustain the selected multiplier. */
static bool advance(uint32_t *target_us, uint64_t *tick_fraction)
{
    if (training_present) {
        training_present = false;
        if (!speed_index && emulator_training_gauge() && emulator_training_full()) {
            /* The swap has just reached VBlank. Give the displayed peak one
               refresh before advancing past the firmware's input window. */
            *target_us = emulator_time();
            *tick_fraction = 0;
            return true;
        }
    }
    if (!speed_index) {
        bool ok = true;
        if (emulator_training_gauge()) {
            bool was_full = emulator_training_full();
            uint32_t now = emulator_time();
            while ((int32_t)(*target_us - now) > 0) {
                uint32_t remaining = *target_us - now;
                if (!emulator_run_until(now + (remaining < 250 ? remaining : 250))) {
                    ok = false;
                    break;
                }
                now = emulator_time();
                bool full = emulator_training_full();
                if (full && !was_full && emulator_training_gauge()) {
                    /* Present the peak before using the rest of this interval.
                       Align it to VBlank without changing the ROM's window. */
                    training_present = true;
                    *target_us = now;
                    *tick_fraction = 0;
                    break;
                }
                was_full = full;
            }
        } else {
            ok = emulator_run_until(*target_us);
        }
        emulator_take_call_edge();
        return ok;
    }

    const uint64_t end_tick = svcGetSystemTick() + SYSCLOCK_ARM11 / 125;
    uint32_t current_us = emulator_time();
    while ((int32_t)(*target_us - current_us) > 0) {
        uint32_t remaining_us = *target_us - current_us;
        uint32_t slice_us = remaining_us < 2000 ? remaining_us : 2000;
        if (!emulator_run_until(current_us + slice_us)) return false;
        current_us = emulator_time();
        if (emulator_take_call_edge()) {
            speed_index = 0;
            *target_us = current_us;
            *tick_fraction = 0;
            audio_mute_buzzer(false);
            break;
        }
        if (svcGetSystemTick() >= end_tick) {
            /* Discard scheduling debt, keeping every step actually executed. */
            if ((int32_t)(*target_us - current_us) > 0) *target_us = current_us;
            break;
        }
    }
    return true;
}

static bool loaded, running, dirty, resuming;
static Notice notice = UI_NO_NOTICE;
static uint64_t notice_until, last_save;

static void show_notice(Notice message)
{
    notice = message;
    notice_until = svcGetSystemTick() + (uint64_t)SYSCLOCK_ARM11 * 4;
}

static void finish_battle(void)
{
    battle_clear();
    battle_pending = battle_active = battle_result_seen = code_battle = false;
    if (battle_music) {
        if (!music_select(appearance.music)) music_select(0);
        battle_music = false;
    }
}

static void update_battle(void)
{
    unsigned step = emulator_battle_step();
    uint32_t elapsed = emulator_time() - battle_started;
    if (battle_pending && battle_connected() && step >= 3 && step <= 6) {
        battle_pending = false;
        battle_active = true;
        unsigned track = code_battle ? MUSIC_BATTLE_WIRELESS :
                         opponent < 3 ? MUSIC_BATTLE_CHILD :
                         opponent < 9 ? MUSIC_BATTLE_ADULT :
                         opponent < 12 ? MUSIC_BATTLE_PERFECT : MUSIC_BATTLE_BONUS;
        battle_music = appearance.music && music_select(track);
    }
    if (battle_active && step == 7 && !battle_result_seen) {
        battle_result_seen = true;
        if (!code_battle && emulator_battle_result() == 1 && !roster_win(roster_page, opponent))
            show_notice(UI_SAVE_FAILED);
    }
    if ((battle_active && (step < 3 || (battle_result_seen && step != 7) || elapsed >= 60000000)) ||
               (battle_pending && elapsed >= 5000000)) {
        finish_battle();
    }
}

static uint8_t capture_opening(void)
{
    static uint8_t snapshot[EMULATOR_STATE_CAPACITY];
    if (!emulator_battle_ready() || !emulator_snapshot(snapshot)) return 0;
    audio_mute_buzzer(true);
    battle_capture();
    uint32_t start = emulator_time();
    emulator_buttons(2);
    bool ok = emulator_run_until(start + 120000);
    emulator_buttons(0);
    for (uint32_t elapsed = 130000; ok && elapsed <= 750000 && !battle_captured_opening();
         elapsed += 10000)
        ok = emulator_run_until(start + elapsed);
    uint8_t opening = ok ? battle_captured_opening() : 0;
    emulator_restore(snapshot);
    audio_mute_buzzer(speed_index != 0);
    return opening;
}

static bool save_current(bool manual)
{
    if (!loaded || !running || (!dirty && !manual)) return true;
    if (!slot_save(active_slot, appearance, false)) {
        show_notice(UI_SAVE_FAILED);
        return false;
    }
    slot_remember(active_slot);
    dirty = false;
    last_save = svcGetSystemTick();
    if (manual) show_notice(UI_SAVED);
    return true;
}

static void activate_slot(unsigned slot)
{
    active_slot = slot;
    training_present = false;
    speed_index = 0;
    choosing_version = customising = replacing_slot = missing_slot_rom = false;
    audio_mute_buzzer(false);
    loaded = running = true;
    dirty = false;
    last_save = svcGetSystemTick();
    notice = UI_NO_NOTICE;
    audio_clear();
    if (!music_select(appearance.music)) music_select(0);
}

static bool open_slot(unsigned slot)
{
    SlotResult result = slot_load(slot, &appearance);
    if (result == SLOT_ERROR) {
        show_notice(UI_LOAD_FAILED);
        return false;
    }
    if (result == SLOT_EMPTY || result == SLOT_ROM_MISSING) {
        active_slot = slot;
        speed_index = 0;
        loaded = running = false;
        appearance = (Appearance){0};
        missing_slot_rom = result == SLOT_ROM_MISSING;
        replacing_slot = missing_slot_rom;
        choosing_version = true;
        customising = false;
        music_select(0);
        notice = UI_NO_NOTICE;
        audio_mute_buzzer(true);
    } else {
        activate_slot(slot);
        slot_remember(slot);
        if (result == SLOT_BACKUP) show_notice(UI_BACKUP);
    }
    return true;
}

static uint8_t cycle(uint8_t selected, unsigned count, bool forward)
{
    return (selected + (forward ? 1 : count - 1)) % count;
}

static void customise(int action)
{
    switch (action) {
        case UI_BACKGROUND_PREV: case UI_BACKGROUND_NEXT:
            appearance.background = cycle(appearance.background, BACKGROUND_COUNT, action == UI_BACKGROUND_NEXT);
            break;
        case UI_FRAME_PREV: case UI_FRAME_NEXT:
            appearance.frame = cycle(appearance.frame, FRAME_COUNT, action == UI_FRAME_NEXT);
            break;
        case UI_BRICKS_PREV: case UI_BRICKS_NEXT:
            appearance.bricks = cycle(appearance.bricks, BRICKS_COUNT, action == UI_BRICKS_NEXT);
            break;
        case UI_MUSIC_OFF: case UI_MUSIC_CITY: case UI_MUSIC_GEAR: case UI_MUSIC_BEET: {
            unsigned choice = action - UI_MUSIC_OFF;
            if (choice == appearance.music) return;
            if (!music_select(choice)) {
                show_notice(UI_MUSIC_ERROR);
                return;
            }
            appearance.music = choice;
            break;
        }
        case UI_BACK:
            customising = false;
            save_current(false);
            return;
        default: return;
    }
    dirty = true;
}

static unsigned reset_countdown(int pressed, bool touching, uint64_t now)
{
    if (!customising || pressed != UI_RESET || !touching || !reset_hold) {
        reset_hold = 0;
        return 0;
    }
    uint64_t seconds = (now - reset_hold) / SYSCLOCK_ARM11;
    if (seconds < 5) return 5 - (unsigned)seconds;
    reset_hold = 0;
    if (!save_current(false)) return 0;

    /* Commit the replacement only when a new ROM is picked and saved. */
    loaded = running = customising = false;
    replacing_slot = choosing_version = true;
    speed_index = 0;
    music_select(0);
    audio_mute_buzzer(true);
    return 0;
}

static void close_wireless(bool rollback)
{
    wireless_close(rollback);
    wireless_session = false;
    if (wireless_music) {
        if (!music_select(appearance.music)) music_select(0);
        wireless_music = false;
    }
}

static void lifecycle(APT_HookType hook, void *context)
{
    (void)context;
    if (hook == APTHOOK_ONSLEEP || hook == APTHOOK_ONSUSPEND) {
        reset_hold = 0;
        if (wireless_session) {
            close_wireless(true);
            choosing_opponent = true;
        }
        save_current(false);
    }
    if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) resuming = true;
}

int main(void)
{
    gfxInitDefault();
    aptHookCookie cookie;
    aptHook(&cookie, lifecycle, NULL);

    bool core_ok = emulator_init();
    bool sound_ok = false;
    if (core_ok) {
        available_roms = roms_scan("sdmc:/3ds/DigitalMonster/roms");
        slots_init("sdmc:/3ds/DigitalMonster/saves");
        roster_load("sdmc:/3ds/DigitalMonster/saves");
        sound_ok = R_SUCCEEDED(audio_init());
        if (sound_ok && music_init())
            music_mask = music_scan("sdmc:/3ds/DigitalMonster/music");
        unsigned startup_slot = slot_last_opened();
        bool opened = open_slot(startup_slot);
        if (!opened && startup_slot != 0) opened = open_slot(0);
        if (!opened && !available_roms) choosing_version = true;
        second_file_page = active_slot >= SLOTS_PER_PAGE;
    }

    uint32_t target_us = 0;
    uint64_t tick_fraction = 0;
    uint64_t previous_ticks = svcGetSystemTick();
    int pressed = -1;
    unsigned previous_buttons = 0;
    uint32_t button_started[3] = {0};
    unsigned latched_buttons = 0;
    bool swallow_buttons = false;
    while (aptMainLoop()) {
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        uint64_t now_ticks = svcGetSystemTick();
        if (down & KEY_START) {
            if (wireless_session) {
                close_wireless(true);
                target_us = emulator_time();
                tick_fraction = 0;
            }
            if (save_current(false)) break;
        }
        if (resuming) {
            target_us = emulator_time();
            tick_fraction = 0;
            previous_buttons = latched_buttons = 0;
            audio_clear();
        }

        bool redraw = resuming;

        if (!(held & KEY_TOUCH)) pressed = -1;
        if (choosing_version && missing_slot_rom && (down & KEY_B)) {
            choosing_version = replacing_slot = false;
            held &= ~KEY_B;
            down &= ~KEY_B;
        } else if (replacing_slot && (down & KEY_B) && open_slot(active_slot)) {
            target_us = 0;
            tick_fraction = 0;
            previous_ticks = now_ticks;
            held &= ~KEY_B;
            down &= ~KEY_B;
        }
        if (online_menu) {
            pressed = -1;
            int action = -1;
            if (down & KEY_B) action = UI_ONLINE_BACK;
            else if (down & KEY_TOUCH) {
                touchPosition touch;
                hidTouchRead(&touch);
                action = ui_online_hit(touch.px, touch.py);
            }
            if (action >= 0) audio_button();
            if (action == UI_ONLINE_BACK) {
                online_menu = false;
                swallow_buttons = true;
                notice = UI_NO_NOTICE;
            } else if (action == UI_ONLINE_CREATE) {
                uint8_t opening = capture_opening();
                target_us = emulator_time();
                tick_fraction = 0;
                notice = UI_NO_NOTICE;
                if (!challenge_encode(opening, (uint32_t)svcGetSystemTick(), online_code)) {
                    online_code[0] = 0;
                    show_notice(UI_ONLINE_INVALID);
                }
                redraw = true;
            } else if (action == UI_ONLINE_ENTER) {
                SwkbdState keyboard;
                char text[CHALLENGE_LENGTH + 1] = {0};
                swkbdInit(&keyboard, SWKBD_TYPE_NORMAL, 2, CHALLENGE_LENGTH);
                swkbdSetHintText(&keyboard, "Enter a battle code");
                swkbdSetValidation(&keyboard, SWKBD_FIXEDLEN, 0, 0);
                uint8_t opening;
                if (swkbdInputText(&keyboard, text, sizeof text) == SWKBD_BUTTON_CONFIRM) {
                    if (challenge_decode(text, &opening) && emulator_battle_ready()) {
                        online_menu = wireless_role = choosing_opponent = false;
                        code_battle = battle_pending = true;
                        battle_started = emulator_time();
                        battle_choose(opening & 15, opening >> 4);
                        speed_index = 0;
                        target_us = battle_started;
                        tick_fraction = 0;
                        audio_mute_buzzer(false);
                        notice = UI_NO_NOTICE;
                    } else show_notice(UI_ONLINE_INVALID);
                }
                held = down = 0;
                swallow_buttons = true;
                previous_ticks = now_ticks = svcGetSystemTick();
                redraw = true;
            }
        } else if (wireless_session || wireless_role) {
            pressed = -1;
            int action = -1;
            if (down & KEY_B) action = UI_WIRELESS_BACK;
            else if ((down & KEY_TOUCH) && (!wireless_session || wireless_status != WIRELESS_BATTLE)) {
                touchPosition touch;
                hidTouchRead(&touch);
                action = ui_wireless_hit(touch.px, touch.py, wireless_role && wireless_request < 0);
            }
            if (action == UI_WIRELESS_BACK) {
                if (wireless_session) close_wireless(true);
                wireless_session = wireless_role = false;
                wireless_request = -1;
                choosing_opponent = true;
                if (notice == UI_WIRELESS_ERROR) notice = UI_NO_NOTICE;
                swallow_buttons = true;
                target_us = emulator_time();
                tick_fraction = 0;
                audio_clear();
                if (!(down & KEY_B)) audio_button();
            } else if (action == UI_WIRELESS_ONLINE) {
                online_menu = true;
                online_code[0] = 0;
                notice = UI_NO_NOTICE;
                audio_button();
            } else if (wireless_request >= 0) {
                wireless_hosting = wireless_request == UI_WIRELESS_HOST;
                wireless_request = -1;
                if (wireless_open(wireless_hosting)) {
                    wireless_role = false;
                    wireless_session = true;
                    wireless_status = WIRELESS_WAIT;
                    speed_index = 0;
                    audio_mute_buzzer(false);
                    previous_ticks = now_ticks;
                } else show_notice(UI_WIRELESS_ERROR);
            } else if (action == UI_WIRELESS_HOST || action == UI_WIRELESS_JOIN) {
                wireless_request = action;
                if (notice == UI_WIRELESS_ERROR) notice = UI_NO_NOTICE;
                audio_button();
            }
        } else if (choosing_opponent) {
            pressed = -1;
            int action = -1;
            if (down & KEY_B) {
                action = UI_ROSTER_EXIT;
            } else if (down & KEY_TOUCH) {
                touchPosition touch;
                hidTouchRead(&touch);
                action = ui_roster_hit(touch.px, touch.py, roster_page,
                                       roster_progress[roster_page]);
            }
            if (action == UI_ROSTER_EXIT) {
                choosing_opponent = false;
                swallow_buttons = true;
                audio_button();
            } else if (action == UI_ROSTER_WIRELESS) {
                wireless_role = true;
                audio_button();
            } else if (action == UI_ROSTER_NEXT || action == UI_ROSTER_PREV) {
                roster_page = cycle(roster_page, ROSTER_PAGES, action == UI_ROSTER_NEXT);
                audio_button();
            } else if (action >= 0) {
                opponent = (unsigned)action;
                choosing_opponent = false;
                battle_pending = true;
                battle_started = emulator_time();
                battle_choose(opponent_slots[opponent], opponent == 12 ? 4 : 0);
                speed_index = 0;
                target_us = battle_started;
                tick_fraction = 0;
                audio_mute_buzzer(false);
                audio_button();
                swallow_buttons = true;
            }
        } else if ((down & KEY_TOUCH) && core_ok) {
            touchPosition touch;
            hidTouchRead(&touch);
            if (choosing_version) {
                int version = ui_version_hit(touch.px, touch.py, available_roms);
                if (version >= 0) {
                    if (roms_open((unsigned)version)) {
                        slot_start_fresh();
                        Appearance defaults = {0};
                        if (replacing_slot && !slot_save(active_slot, defaults, true)) {
                            show_notice(UI_SAVE_FAILED);
                        } else {
                            bool committed = replacing_slot;
                            appearance = defaults;
                            activate_slot(active_slot);
                            if (committed) {
                                slot_remember(active_slot);
                            } else {
                                dirty = true;
                                save_current(false);
                            }
                            target_us = 0;
                            tick_fraction = 0;
                            previous_ticks = now_ticks;
                            audio_button();
                        }
                    } else show_notice(UI_ROM_LOAD_FAILED);
                }
                pressed = -1;
            } else pressed = ui_hit(touch.px, touch.py, active_slot, second_file_page, appearance.frame,
                                    customising, music_mask);
            if ((battle_pending || battle_active) && pressed >= UI_CUSTOMIZE) pressed = -1;
            if (pressed >= UI_SAVE && (pressed < UI_FILE_1 || pressed >= UI_BACK))
                audio_button();
            if (customising) {
                if (pressed == UI_RESET) reset_hold = now_ticks;
                else customise(pressed);
            } else if (pressed == UI_PAGE_SWAP) {
                second_file_page = !second_file_page;
                pressed = -1;
            } else if (pressed >= UI_FILE_1 && pressed < UI_BACK) {
                unsigned slot = pressed - UI_FILE_1;
                if ((!loaded || slot != active_slot) && save_current(false) && open_slot(slot)) {
                    target_us = 0;
                    tick_fraction = 0;
                    latched_buttons = 0;
                    previous_ticks = now_ticks;
                }
            } else if (pressed == UI_SAVE) {
                if (loaded) save_current(true);
            } else if (pressed == UI_CUSTOMIZE && running) {
                customising = true;
                pressed = -1;
            } else if (running && (pressed == UI_SLOWER || pressed == UI_FASTER)) {
                unsigned before = speed_index;
                if (pressed == UI_SLOWER && speed_index > 0) --speed_index;
                if (pressed == UI_FASTER && speed_index + 1 < SPEED_COUNT) ++speed_index;
                if (before != speed_index) {
                    target_us = emulator_time();
                    tick_fraction = 0;
                    previous_ticks = now_ticks;
                    audio_mute_buzzer(speed_index != 0);
                }
            }
        }
        bool reset_touch = false;
        if (pressed == UI_RESET && (held & KEY_TOUCH)) {
            touchPosition touch;
            hidTouchRead(&touch);
            reset_touch = ui_hit(touch.px, touch.py, active_slot, second_file_page, appearance.frame,
                                 true, music_mask) == UI_RESET;
        }
        unsigned countdown = reset_countdown(pressed, reset_touch, now_ticks);
        if (!reset_touch && pressed == UI_RESET) pressed = -1;
        if (running && !wireless_session) {
            u32 sampled = held | down;
            unsigned buttons = ((sampled & KEY_X || pressed == UI_A) ? 4 : 0) |
                               ((sampled & KEY_A || pressed == UI_B) ? 2 : 0) |
                               ((sampled & KEY_B || pressed == UI_C) ? 1 : 0);
            if (swallow_buttons && !(held & (KEY_X | KEY_A | KEY_B | KEY_TOUCH)))
                swallow_buttons = false;
            if (!choosing_opponent && !battle_pending && !battle_active &&
                !swallow_buttons && (buttons & ~previous_buttons & 6) && emulator_battle_ready()) {
                choosing_opponent = true;
                customising = false;
                reset_hold = 0;
                swallow_buttons = true;
                pressed = -1;
                target_us = emulator_time();
                tick_fraction = 0;
            }
            unsigned new_buttons = ((down & KEY_X) ? 4 : 0) |
                                   ((down & KEY_A) ? 2 : 0) |
                                   ((down & KEY_B) ? 1 : 0);
            previous_buttons = buttons;
            if (battle_pending) {
                latched_buttons = 0;
                buttons = emulator_time() - battle_started < 120000 ? 2 : 0;
            } else if (battle_active || choosing_opponent || swallow_buttons) {
                latched_buttons = buttons = 0;
            } else {
                /* A one-refresh tap can fall between the toy's polls. Keep
                   each detected press visible for a short emulated interval. */
                uint32_t now = emulator_time();
                for (unsigned i = 0; i < 3; ++i) {
                    unsigned bit = 1u << i;
                    if (new_buttons & bit) {
                        button_started[i] = now;
                        latched_buttons |= bit;
                    }
                    if (now - button_started[i] >= 66000) latched_buttons &= ~bit;
                }
                buttons |= latched_buttons;
            }
            emulator_buttons(buttons);
        } else {
            previous_buttons = latched_buttons = 0;
        }
        if (wireless_session) {
            uint64_t elapsed = (now_ticks - previous_ticks) * 1000000u / SYSCLOCK_ARM11;
            WirelessStatus previous_status = wireless_status;
            wireless_status = wireless_tick(elapsed > 33334 ? 33334 : (uint32_t)elapsed);
            if (wireless_status == WIRELESS_BATTLE) {
                choosing_opponent = false;
                if (previous_status != WIRELESS_BATTLE && appearance.music)
                    wireless_music = music_select(MUSIC_BATTLE_WIRELESS);
            }
            if (wireless_status == WIRELESS_DONE || wireless_status == WIRELESS_ERROR) {
                bool failed = wireless_status == WIRELESS_ERROR;
                close_wireless(failed);
                choosing_opponent = failed;
                target_us = emulator_time();
                tick_fraction = 0;
                swallow_buttons = true;
                if (failed) {
                    wireless_role = true;
                    audio_clear();
                    show_notice(UI_WIRELESS_ERROR);
                } else dirty = true;
            }
        } else if (running && !choosing_opponent) {
            if (!resuming) {
                uint64_t scaled = (now_ticks - previous_ticks) * speeds[speed_index] *
                    1000000u + tick_fraction;
                target_us += (uint32_t)(scaled / SYSCLOCK_ARM11);
                tick_fraction = scaled % SYSCLOCK_ARM11;
            }
            if (advance(&target_us, &tick_fraction)) dirty = true;
            else running = false;
            if (battle_pending || battle_active) {
                if (running) update_battle();
                else finish_battle();
            }
            if (now_ticks >= last_save && now_ticks - last_save >= (uint64_t)SYSCLOCK_ARM11 * 900) {
                save_current(false);
                last_save = svcGetSystemTick();
            }
        }
        previous_ticks = now_ticks;
        resuming = false;

        music_update();
        if (notice != UI_NO_NOTICE && now_ticks >= notice_until) notice = UI_NO_NOTICE;
        Notice display_notice = notice;
        if (display_notice == UI_NO_NOTICE && missing_slot_rom) display_notice = UI_SAVE_ROM_MISSING;
        if (!core_ok) display_notice = UI_ROM_ERROR;
        else if (display_notice == UI_NO_NOTICE && !loaded && !choosing_version) display_notice = UI_LOAD_FAILED;
        else if (display_notice == UI_NO_NOTICE && loaded && !running) display_notice = UI_STOPPED;
        else if (display_notice == UI_NO_NOTICE && !sound_ok) display_notice = UI_AUDIO_ERROR;
        if (wireless_role && display_notice != UI_WIRELESS_ERROR) display_notice = UI_WIRELESS_ROLE;
        if (wireless_request >= 0) display_notice = UI_WIRELESS_LINK;
        if (wireless_session && wireless_status == WIRELESS_WAIT)
            display_notice = wireless_hosting ? UI_WIRELESS_WAIT : UI_WIRELESS_LINK;
        if (wireless_session && wireless_status == WIRELESS_LINK) display_notice = UI_WIRELESS_LINK;
        if (online_menu) display_notice = notice == UI_ONLINE_INVALID ? UI_ONLINE_INVALID : UI_ONLINE_MENU;
        draw_top(appearance.background, redraw);
        uint8_t *bottom = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
        int versions = choosing_version ? (int)available_roms : -1;
        if (ui_draw(bottom, active_slot, second_file_page, speed_index, pressed, display_notice, versions,
                    appearance, customising, countdown, music_mask,
                    choosing_opponent ? (int)roster_page : -1,
                    choosing_opponent ? roster_progress[roster_page] : 0, online_menu ? online_code : "", redraw)) {
            unsigned offset, bytes;
            ui_dirty_span(&offset, &bytes);
            GSPGPU_FlushDataCache(bottom + offset, bytes);
            gfxScreenSwapBuffers(GFX_BOTTOM, false);
        }
        gspWaitForVBlank();
    }
    if (wireless_session) close_wireless(true);
    save_current(false);
    aptUnhook(&cookie);
    music_select(0);
    audio_exit();
    music_exit();
    gfxExit();
    return 0;
}
