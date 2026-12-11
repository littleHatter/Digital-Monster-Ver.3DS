/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "roster.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

unsigned roster_progress[ROSTER_PAGES];
static const char *save_directory;
static unsigned next_copy;

static void path_for(char path[128], unsigned copy)
{
    snprintf(path, 128, "%s/BattleRoster.%u", save_directory, copy);
}

void roster_load(const char *directory)
{
    save_directory = directory;
    unsigned best = 0;
    memset(roster_progress, 0, sizeof roster_progress);
    next_copy = 0;
    for (unsigned copy = 0; copy < 2; ++copy) {
        char path[128];
        path_for(path, copy);
        FILE *file = fopen(path, "rb");
        if (!file) continue;
        unsigned char record[4 + ROSTER_PAGES * 2];
        bool valid = fread(record, 1, sizeof record, file) == sizeof record &&
                     fgetc(file) == EOF && !ferror(file) && !memcmp(record, "DMR1", 4);
        fclose(file);
        unsigned total = 0;
        for (unsigned page = 0; valid && page < ROSTER_PAGES; ++page) {
            unsigned count = record[4 + page];
            valid = count <= ROSTER_SIZE && record[4 + ROSTER_PAGES + page] == 255 - count;
            total += count;
        }
        if (valid && total >= best) {
            best = total;
            next_copy = 1 - copy;
            for (unsigned page = 0; page < ROSTER_PAGES; ++page)
                roster_progress[page] = record[4 + page];
        }
    }
}

bool roster_win(unsigned page, unsigned opponent)
{
    if (page >= ROSTER_PAGES || opponent >= ROSTER_SIZE ||
        opponent != roster_progress[page]) return true;
    if (mkdir(save_directory, 0777) != 0 && errno != EEXIST) return false;
    unsigned char record[4 + ROSTER_PAGES * 2] = {'D', 'M', 'R', '1'};
    for (unsigned i = 0; i < ROSTER_PAGES; ++i) {
        unsigned count = roster_progress[i] + (i == page);
        record[4 + i] = count;
        record[4 + ROSTER_PAGES + i] = 255 - count;
    }
    char path[128];
    path_for(path, next_copy);
    FILE *file = fopen(path, "wb");
    if (!file) return false;
    bool ok = fwrite(record, 1, sizeof record, file) == sizeof record &&
              fflush(file) == 0 && fsync(fileno(file)) == 0;
    if (fclose(file) != 0) ok = false;
    if (!ok) return false;
    next_copy = 1 - next_copy;
    ++roster_progress[page];
    return true;
}
