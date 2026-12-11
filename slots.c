/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "slots.h"
#include "emulator.h"
#include "roms.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { HEADER_SIZE = 24, APPEARANCE_SIZE = 4 };
static const char *save_directory;
static uint8_t fresh[EMULATOR_STATE_CAPACITY];
static uint8_t candidate[2][EMULATOR_STATE_CAPACITY + APPEARANCE_SIZE];
static uint8_t snapshot[EMULATOR_STATE_CAPACITY + APPEARANCE_SIZE];
static uint32_t state_size;
static unsigned remembered_slot = SLOT_COUNT;

static uint32_t read32(const uint8_t *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 |
           (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static void write32(uint8_t *data, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) data[i] = value >> (8 * i);
}

static uint32_t checksum(const uint8_t *data, uint32_t count)
{
    uint32_t crc = ~0u;
    while (count--) {
        crc ^= *data++;
        for (unsigned i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void path_for(char path[128], unsigned slot, unsigned copy)
{
    const char *const suffixes[] = {"sav", "bak", "tmp"};
    snprintf(path, 128, "%s/File%u.%s", save_directory, slot + 1, suffixes[copy]);
}

typedef struct { SlotResult result; uint32_t sequence, rom_id; Appearance appearance; } Copy;

static Copy read_copy(unsigned slot, unsigned copy)
{
    char path[128];
    path_for(path, slot, copy);
    FILE *stream = fopen(path, "rb");
    if (!stream) return (Copy){errno == ENOENT ? SLOT_EMPTY : SLOT_ERROR, 0};

    uint8_t header[HEADER_SIZE];
    bool full_header = fread(header, 1, sizeof header, stream) == sizeof header;
    uint32_t length = full_header ? read32(header + 12) : 0;
    bool legacy = full_header && header[3] == 1;
    bool valid = full_header && memcmp(header, "DM3", 3) == 0 &&
        (legacy || header[3] == 2) &&
        length == state_size + (legacy ? 0 : APPEARANCE_SIZE) &&
        read32(header + 20) == checksum(header, 20) &&
        fread(candidate[copy], 1, length, stream) == length &&
        read32(header + 16) == checksum(candidate[copy], length) &&
        fgetc(stream) == EOF && !ferror(stream);
    fclose(stream);
    if (!valid) return (Copy){.result = SLOT_ERROR};
    const uint8_t *settings = candidate[copy] + state_size;
    Appearance appearance = {0};
    if (!legacy) {
        appearance.background = settings[0] < BACKGROUND_COUNT ? settings[0] : 0;
        appearance.frame = settings[1] < FRAME_COUNT ? settings[1] : 0;
        appearance.bricks = settings[2] < BRICKS_COUNT ? settings[2] : 0;
        appearance.music = settings[3] < MUSIC_COUNT ? settings[3] : 0;
    }
    return (Copy){SLOT_LOADED, read32(header + 8), read32(header + 4), appearance};
}

static int latest(const Copy copies[2])
{
    if (copies[0].result != SLOT_LOADED)
        return copies[1].result == SLOT_LOADED ? 1 : -1;
    return copies[1].result == SLOT_LOADED &&
           (int32_t)(copies[1].sequence - copies[0].sequence) > 0 ? 1 : 0;
}

void slots_init(const char *directory)
{
    save_directory = directory;
    state_size = emulator_snapshot(fresh);
}

unsigned slot_last_opened(void)
{
    char path[128];
    snprintf(path, sizeof path, "%s/last-slot", save_directory);
    remembered_slot = SLOT_COUNT;
    FILE *stream = fopen(path, "rb");
    if (stream) {
        int value = fgetc(stream);
        if (value >= 0 && value < SLOT_COUNT && fgetc(stream) == EOF && !ferror(stream))
            remembered_slot = (unsigned)value;
        fclose(stream);
    }
    return remembered_slot < SLOT_COUNT ? remembered_slot : 0;
}

void slot_remember(unsigned slot)
{
    if (slot >= SLOT_COUNT || slot == remembered_slot) return;
    char path[128], temporary[128];
    snprintf(path, sizeof path, "%s/last-slot", save_directory);
    snprintf(temporary, sizeof temporary, "%s/last-slot.tmp", save_directory);
    FILE *stream = fopen(temporary, "wb");
    if (!stream) return;
    bool ok = fputc((int)slot, stream) != EOF &&
              fflush(stream) == 0 && fsync(fileno(stream)) == 0;
    if (fclose(stream) != 0) ok = false;
    if (ok && (remove(path) == 0 || errno == ENOENT) && rename(temporary, path) == 0)
        remembered_slot = slot;
    else
        remove(temporary);
}

SlotResult slot_load(unsigned slot, Appearance *appearance)
{
    Copy copies[] = {read_copy(slot, 0), read_copy(slot, 1)};
    int current = latest(copies);
    if (current >= 0) {
        if (!roms_open_id(copies[current].rom_id)) return SLOT_ROM_MISSING;
        emulator_restore(candidate[current]);
        *appearance = copies[current].appearance;
        return copies[1 - current].result == SLOT_ERROR ? SLOT_BACKUP : SLOT_LOADED;
    }
    if (copies[0].result == SLOT_ERROR || copies[1].result == SLOT_ERROR) return SLOT_ERROR;
    return SLOT_EMPTY;
}

void slot_start_fresh(void) { emulator_restore(fresh); }

bool slot_save(unsigned slot, Appearance appearance, bool replace_rom)
{
    if (mkdir(save_directory, 0777) != 0 && errno != EEXIST) return false;
    Copy copies[] = {read_copy(slot, 0), read_copy(slot, 1)};
    int current = latest(copies);
    if (current < 0 && (copies[0].result == SLOT_ERROR || copies[1].result == SLOT_ERROR))
        return false;
    if (current >= 0 && !replace_rom && copies[current].rom_id != emulator_rom_id()) return false;
    if (emulator_snapshot(snapshot) != state_size) return false;

    snapshot[state_size] = appearance.background;
    snapshot[state_size + 1] = appearance.frame;
    snapshot[state_size + 2] = appearance.bricks;
    snapshot[state_size + 3] = appearance.music;
    uint32_t length = state_size + APPEARANCE_SIZE;
    uint8_t header[HEADER_SIZE] = {'D', 'M', '3', 2};
    write32(header + 4, emulator_rom_id());
    write32(header + 8, current < 0 ? 1 : copies[current].sequence + 1);
    write32(header + 12, length);
    write32(header + 16, checksum(snapshot, length));
    write32(header + 20, checksum(header, 20));

    char temporary[128], destination[128];
    path_for(temporary, slot, 2);
    path_for(destination, slot, current < 0 ? 0 : 1 - current);
    FILE *stream = fopen(temporary, "wb");
    if (!stream) return false;
    bool ok = fwrite(header, 1, sizeof header, stream) == sizeof header &&
        fwrite(snapshot, 1, length, stream) == length &&
        fflush(stream) == 0 && fsync(fileno(stream)) == 0;
    if (fclose(stream) != 0) ok = false;
    if (ok && (remove(destination) == 0 || errno == ENOENT))
        ok = rename(temporary, destination) == 0;
    else ok = false;
    if (!ok) remove(temporary);
    return ok;
}
