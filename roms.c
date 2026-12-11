/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "roms.h"
#include "emulator.h"
#include <stdio.h>

static const char *rom_directory;
static const char *const names[ROM_COUNT] = {
    "DigimonV1", "DigimonV2", "DigimonV3", "DigimonV4", "DigimonV5", "DigimonV6",
    "DigimonEX1", "DigimonEX2", "DigimonEX3"
};
static uint32_t ids[ROM_COUNT];
static unsigned available;

static void rom_path(char path[128], unsigned index)
{
    snprintf(path, 128, "%s/%s.bin", rom_directory, names[index]);
}

unsigned roms_scan(const char *directory)
{
    rom_directory = directory;
    available = 0;
    for (unsigned i = 0; i < ROM_COUNT; ++i) {
        char path[128];
        rom_path(path, i);
        if (emulator_read_rom(path, &ids[i], false, false)) available |= 1u << i;
    }
    return available;
}

bool roms_open(unsigned index)
{
    if (index >= ROM_COUNT || !(available & (1u << index))) return false;
    char path[128];
    rom_path(path, index);
    return emulator_read_rom(path, &ids[index], true, true);
}

bool roms_open_id(uint32_t id)
{
    for (unsigned i = 0; i < ROM_COUNT; ++i)
        if ((available & (1u << i)) && ids[i] == id && roms_open(i)) return true;
    return false;
}
