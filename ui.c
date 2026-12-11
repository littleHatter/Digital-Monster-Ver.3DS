/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "ui.h"
#include "challenge.h"
#include "slots.h"
#include "roms.h"
#include "roster.h"
#include <string.h>

enum { HEIGHT = 240 };
typedef struct { unsigned x, y, width, height; const unsigned char *pixels; } Layer;
#include "bottom_art.h"

static unsigned alpha_at(const Layer *layer, unsigned x, unsigned y)
{
    if (x < layer->x || x >= layer->x + layer->width ||
        y < layer->y || y >= layer->y + layer->height) return 0;
    size_t index = (x - layer->x) * layer->height + layer->height - 1 - (y - layer->y);
    return layer->pixels[4 * index + 3];
}

enum { GAME_BUTTONS = UI_FILE_1, CUSTOM_BUTTONS = 15 };
static const int custom_actions[CUSTOM_BUTTONS] = {
    UI_A, UI_B, UI_C, UI_BACK, UI_BACKGROUND_PREV, UI_BACKGROUND_NEXT,
    UI_FRAME_PREV, UI_FRAME_NEXT, UI_BRICKS_PREV, UI_BRICKS_NEXT,
    UI_RESET, UI_MUSIC_OFF, UI_MUSIC_CITY, UI_MUSIC_GEAR, UI_MUSIC_BEET
};

static bool button_visible(int action, unsigned music_mask)
{
    if (action <= UI_MUSIC_OFF) return true;
    return (music_mask & (1u << (action - UI_MUSIC_OFF))) != 0;
}

int ui_hit(unsigned x, unsigned y, unsigned active, bool second_page, unsigned frame,
           bool custom, unsigned music_mask)
{
    if (custom) {
        const Layer *row = &custom_buttons[frame * CUSTOM_BUTTONS];
        for (unsigned i = 0; i < CUSTOM_BUTTONS; ++i)
            if (button_visible(custom_actions[i], music_mask) && alpha_at(&row[i], x, y) >= 128)
                return custom_actions[i];
        return -1;
    }
    if (alpha_at(&page_swap[frame], x, y) >= 128) return UI_PAGE_SWAP;
    int first = second_page ? SLOTS_PER_PAGE : 0;
    for (int i = first + SLOTS_PER_PAGE - 1; i >= first; --i)
        if (alpha_at(&file_tabs[2 * i + (i == (int)active)], x, y) >= 128)
            return UI_FILE_1 + i;
    const Layer *row = &game_buttons[frame * GAME_BUTTONS];
    for (unsigned i = 0; i < GAME_BUTTONS; ++i)
        if (alpha_at(&row[i], x, y) >= 128) return (int)i;
    return -1;
}

int ui_version_hit(unsigned x, unsigned y, unsigned available)
{
    for (unsigned i = 0; i < ROM_COUNT; ++i)
        if ((available & (1u << i)) && alpha_at(&version_tiles[i], x, y) >= 128)
            return (int)i;
    return -1;
}

int ui_wireless_hit(unsigned x, unsigned y, bool choosing_role)
{
    if (choosing_role && alpha_at(&online_controls[6], x, y) >= 128) return UI_WIRELESS_ONLINE;
    unsigned first = choosing_role ? UI_WIRELESS_HOST : UI_WIRELESS_BACK;
    for (unsigned i = first; i <= UI_WIRELESS_BACK; ++i)
        if (alpha_at(&wireless_controls[i], x, y) >= 128) return (int)i;
    return -1;
}

int ui_online_hit(unsigned x, unsigned y)
{
    for (unsigned i = UI_ONLINE_CREATE; i <= UI_ONLINE_BACK; ++i)
        if (alpha_at(&online_controls[i], x, y) >= 128) return (int)i;
    return -1;
}

int ui_roster_hit(unsigned x, unsigned y, unsigned page, unsigned progress)
{
    if (alpha_at(&roster_controls[1], x, y) >= 128) return UI_ROSTER_PREV;
    if (alpha_at(&roster_controls[2], x, y) >= 128) return UI_ROSTER_NEXT;
    if (alpha_at(&roster_controls[4], x, y) >= 128) return UI_ROSTER_EXIT;
    if (alpha_at(&roster_controls[5], x, y) >= 128) return UI_ROSTER_WIRELESS;
    for (unsigned i = 0; i < ROSTER_SIZE && i <= progress; ++i)
        if (alpha_at(&roster_opponents[page * ROSTER_SIZE + i], x, y) >= 128)
            return (int)i;
    return -1;
}

static void draw_layer_alpha(uint8_t *framebuffer, const Layer *layer, unsigned offset, unsigned opacity)
{
    for (unsigned x = 0; x < layer->width; ++x) {
        unsigned end = layer->y + offset + layer->height;
        uint8_t *dst = framebuffer + 3 * ((layer->x + x) * HEIGHT + HEIGHT - end);
        const unsigned char *src = layer->pixels + 4 * x * layer->height;
        for (unsigned row = 0; row < layer->height; ++row, src += 4, dst += 3) {
            unsigned alpha = (src[3] * opacity + 127) / 255;
            if (!alpha) continue;
            if (alpha == 255) memcpy(dst, src, 3);
            else for (unsigned channel = 0; channel < 3; ++channel)
                dst[channel] = (src[channel] * alpha + dst[channel] * (255 - alpha) + 127) / 255;
        }
    }
}

static void draw_layer(uint8_t *framebuffer, const Layer *layer, unsigned offset)
{
    draw_layer_alpha(framebuffer, layer, offset, 255);
}

static void draw_online(uint8_t *framebuffer, Notice notice, const char *code)
{
    static const char alphabet[] = CHALLENGE_ALPHABET;
    draw_layer(framebuffer, &online_controls[3], 0);
    for (unsigned i = UI_ONLINE_CREATE; i <= UI_ONLINE_BACK; ++i)
        draw_layer(framebuffer, &online_controls[i], 0);
    const Layer *field = &online_controls[4];
    draw_layer(framebuffer, field, 0);
    for (unsigned i = 0; i < CHALLENGE_LENGTH && code[i]; ++i) {
        const char *symbol = strchr(alphabet, code[i]);
        if (!symbol) continue;
        Layer glyph = online_glyphs[symbol - alphabet];
        enum { CODE_CELL_WIDTH = 22 };
        unsigned row_width = CHALLENGE_LENGTH * CODE_CELL_WIDTH;
        glyph.x = field->x + (field->width - row_width) / 2 +
                  CODE_CELL_WIDTH * i + (CODE_CELL_WIDTH - glyph.width) / 2;
        glyph.y = field->y + (field->height - glyph.height) / 2;
        draw_layer(framebuffer, &glyph, 0);
    }
    if (notice == UI_ONLINE_INVALID) draw_layer(framebuffer, &online_controls[5], 0);
}

enum { TOY_BUTTONS = 3, COLUMN_BYTES = HEIGHT * 3, SCREEN_BYTES = 320 * COLUMN_BYTES };
static unsigned dirty_offset, dirty_bytes;

void ui_dirty_span(unsigned *offset, unsigned *bytes)
{
    *offset = dirty_offset;
    *bytes = dirty_bytes;
}

bool ui_draw(uint8_t *framebuffer, unsigned active, bool second_page, unsigned speed_index, int pressed,
             Notice notice, int versions, Appearance appearance, bool custom,
             unsigned countdown, unsigned music_mask, int roster_page, unsigned progress, const char *code, bool force)
{
    static uint8_t clean_strip[SCREEN_BYTES];
    static uint8_t *prepared_buffers[2];
    static unsigned strip_offset, strip_bytes;
    static char displayed_code[CHALLENGE_LENGTH + 1];
    static unsigned shifts[CUSTOM_BUTTONS];
    static unsigned displayed_slot = SLOT_COUNT, displayed_speed, displayed_countdown;
    static Notice displayed_notice;
    static Appearance displayed_appearance;
    static bool displayed_custom, displayed_second_page;
    static int displayed_versions = -1, displayed_roster = -1;
    static unsigned displayed_progress;
    bool scene_changed = force || second_page != displayed_second_page || active != displayed_slot || notice != displayed_notice ||
        speed_index != displayed_speed || versions != displayed_versions ||
        countdown != displayed_countdown || custom != displayed_custom ||
        roster_page != displayed_roster || progress != displayed_progress ||
        strcmp(code, displayed_code) != 0 ||
        memcmp(&appearance, &displayed_appearance, sizeof appearance) != 0;
    if (custom != displayed_custom) memset(shifts, 0, sizeof shifts);

    bool animated = false;
    const unsigned count = custom ? CUSTOM_BUTTONS : GAME_BUTTONS;
    for (unsigned i = 0; i < count; ++i) {
        unsigned before = shifts[i];
        int action = custom ? custom_actions[i] : (int)i;
        if (action == pressed) shifts[i] = 2;
        else if (shifts[i]) --shifts[i];
        if (before != shifts[i]) {
            if (i < TOY_BUTTONS) animated = true;
            else scene_changed = true;
        }
    }
    if (!scene_changed && !animated) return false;

    bool gameplay = !custom && roster_page < 0 && versions < 0 && notice == UI_NO_NOTICE;
    if (scene_changed) memset(prepared_buffers, 0, sizeof prepared_buffers);
    const Layer *buttons = (custom ? custom_buttons : game_buttons) + appearance.frame * count;
    if (gameplay && (framebuffer == prepared_buffers[0] || framebuffer == prepared_buffers[1])) {
        memcpy(framebuffer + strip_offset, clean_strip, strip_bytes);
        for (unsigned i = 0; i < TOY_BUTTONS; ++i)
            draw_layer(framebuffer, &buttons[i], shifts[i]);
        dirty_offset = strip_offset;
        dirty_bytes = strip_bytes;
        return true;
    }
    dirty_offset = 0;
    dirty_bytes = SCREEN_BYTES;

    const unsigned char *base = (custom ? custom_backgrounds : game_backgrounds)[appearance.bricks];
    memcpy(framebuffer, base, SCREEN_BYTES);
    bool wireless_menu = notice >= UI_WIRELESS_ROLE && notice <= UI_WIRELESS_ERROR;
    if (notice == UI_ONLINE_MENU || notice == UI_ONLINE_INVALID) {
        draw_online(framebuffer, notice, code);
    } else if (wireless_menu) {
        draw_layer(framebuffer, &wireless_controls[3], 0);
        if (notice == UI_WIRELESS_ROLE || notice == UI_WIRELESS_ERROR) {
            draw_layer(framebuffer, &wireless_controls[UI_WIRELESS_HOST], 0);
            draw_layer(framebuffer, &wireless_controls[UI_WIRELESS_JOIN], 0);
            draw_layer(framebuffer, &online_controls[6], 0);
        }
        draw_layer(framebuffer, &wireless_controls[UI_WIRELESS_BACK], 0);
        if (notice != UI_WIRELESS_ROLE)
            draw_layer(framebuffer, &wireless_prompts[notice - UI_WIRELESS_WAIT], 0);
    } else {
        draw_layer(framebuffer, &(custom ? custom_decorations : game_decorations)[appearance.frame], 0);
        if (!custom) draw_layer(framebuffer, &speed_labels[speed_index], 0);
        for (unsigned i = gameplay ? TOY_BUTTONS : 0; i < count; ++i) {
            if (custom && !button_visible(custom_actions[i], music_mask)) continue;
            draw_layer(framebuffer, &buttons[i], shifts[i]);
        }

        if (custom) {
            if (countdown) draw_layer(framebuffer, &countdown_art[countdown - 1], 0);
        } else {
            unsigned first = second_page ? SLOTS_PER_PAGE : 0;
            for (unsigned i = first; i < first + SLOTS_PER_PAGE; ++i)
                draw_layer(framebuffer, &file_tabs[2 * i + (i == active)], 0);
            if (versions < 0) draw_layer(framebuffer, &page_swap[appearance.frame], 0);
        }
        if (versions >= 0) {
            draw_layer(framebuffer, &version_panel[0], 0);
            if (!versions) draw_layer(framebuffer, &version_panel[1], 0);
            for (unsigned i = 0; i < ROM_COUNT; ++i)
                if ((unsigned)versions & (1u << i)) draw_layer(framebuffer, &version_tiles[i], 0);
        }
        if (versions < 0 && notice != UI_NO_NOTICE)
            draw_layer(framebuffer, &notices[notice], 0);
        if (versions >= 0) {
            switch (notice) {
                case UI_SAVE_FAILED: draw_layer(framebuffer, &picker_notices[0], 0); break;
                case UI_SAVE_ROM_MISSING: draw_layer(framebuffer, &picker_notices[1], 0); break;
                case UI_ROM_LOAD_FAILED: draw_layer(framebuffer, &picker_notices[2], 0); break;
                default: break;
            }
        }
        if (roster_page >= 0) {
            draw_layer(framebuffer, &roster_controls[0], 0);
            draw_layer(framebuffer, &roster_controls[1], 0);
            draw_layer(framebuffer, &roster_controls[2], 0);
            draw_layer(framebuffer, &roster_captions[roster_page], 0);
            draw_layer(framebuffer, &roster_controls[4], 0);
            draw_layer(framebuffer, &roster_controls[5], 0);
            unsigned visible = progress >= ROSTER_SIZE - 1 ? ROSTER_SIZE : ROSTER_SIZE - 1;
            for (unsigned i = 0; i < visible; ++i)
                draw_layer_alpha(framebuffer, &roster_opponents[roster_page * ROSTER_SIZE + i],
                                 0, i <= progress ? 255 : 51);
            if (progress == ROSTER_SIZE) draw_layer(framebuffer, &roster_controls[3], 0);
        }
    }
    if (gameplay) {
        unsigned first = 320, last = 0;
        for (unsigned i = 0; i < TOY_BUTTONS; ++i) {
            unsigned right = buttons[i].x + buttons[i].width;
            if (buttons[i].x < first) first = buttons[i].x;
            if (right > last) last = right;
        }
        strip_offset = first * COLUMN_BYTES;
        strip_bytes = (last - first) * COLUMN_BYTES;
        memcpy(clean_strip, framebuffer + strip_offset, strip_bytes);
        for (unsigned i = 0; i < TOY_BUTTONS; ++i)
            draw_layer(framebuffer, &buttons[i], shifts[i]);
        prepared_buffers[prepared_buffers[0] != NULL] = framebuffer;
    }
    strcpy(displayed_code, code);
    displayed_second_page = second_page;
    displayed_roster = roster_page;
    displayed_progress = progress;
    displayed_versions = versions;
    displayed_slot = active;
    displayed_notice = notice;
    displayed_speed = speed_index;
    displayed_countdown = countdown;
    displayed_custom = custom;
    displayed_appearance = appearance;
    return true;
}
