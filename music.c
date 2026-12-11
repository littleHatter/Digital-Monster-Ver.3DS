/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "music.h"
#include "appearance.h"
#include <3ds.h>
#include <stdio.h>
#include <string.h>

enum { CHANNEL = 2, BLOCKS = 4, FRAMES = 2048 };
typedef struct {
    long data;
    unsigned rate, start, end;
} Wave;

static const char *const tracks[] = {
    NULL, "city_of_the_beginning.wav", "gear_savanna.wav", "beetland.wav",
    [MUSIC_BATTLE_CHILD] = "normal_battle_2.wav",
    [MUSIC_BATTLE_ADULT] = "event_battle.wav",
    [MUSIC_BATTLE_PERFECT] = "normal_battle.wav",
    [MUSIC_BATTLE_BONUS] = "912_bank_32_seq_03.wav",
    [MUSIC_BATTLE_WIRELESS] = "058_arena_battle_theme_2.wav"
};
static const char *music_directory;
static FILE *stream;
static Wave wave;
static unsigned position;
static ndspWaveBuf buffers[BLOCKS];
static int16_t (*pcm)[FRAMES * 2];

static unsigned le32(const unsigned char *p)
{
    return (unsigned)p[0] | (unsigned)p[1] << 8 |
           (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}

static bool inspect(FILE *file, Wave *result)
{
    unsigned char header[12], chunk[8], details[60];
    if (fseek(file, 0, SEEK_END) || (ftell(file) < 12) || fseek(file, 0, SEEK_SET)) return false;
    if (fread(header, 1, 12, file) != 12 || memcmp(header, "RIFF", 4) ||
        memcmp(header + 8, "WAVE", 4)) return false;
    unsigned size = le32(header + 4);
    if (size < 4 || size > 0x7ffffff7u) return false;
    long end = (long)size + 8;
    if (fseek(file, 0, SEEK_END) || ftell(file) < end || fseek(file, 12, SEEK_SET)) return false;

    Wave info = {0};
    unsigned data_frames = 0, loop_end = 0;
    while (ftell(file) <= end - 8 && fread(chunk, 1, 8, file) == 8) {
        unsigned bytes = le32(chunk + 4);
        long payload = ftell(file);
        if (payload < 0 || bytes > (unsigned)(end - payload)) return false;
        if (memcmp(chunk, "fmt ", 4) == 0 && bytes >= 16) {
            if (fread(details, 1, 16, file) != 16 || le32(details) != 0x00020001u ||
                le32(details + 12) != 0x00100004u) return false;
            info.rate = le32(details + 4);
        } else if (memcmp(chunk, "data", 4) == 0 && bytes % 4 == 0) {
            info.data = payload;
            data_frames = bytes / 4;
        } else if (memcmp(chunk, "smpl", 4) == 0 && bytes >= 60) {
            if (fread(details, 1, 60, file) != 60) return false;
            if (le32(details + 28) && le32(details + 40) == 0 &&
                le32(details + 48) < 0x7fffffffu) {
                info.start = le32(details + 44);
                loop_end = le32(details + 48) + 1;
            }
        }
        if (fseek(file, payload + bytes + (bytes & 1), SEEK_SET)) return false;
    }
    info.end = loop_end ? loop_end : data_frames;
    if (!info.data || info.rate < 8000 || info.rate > 48000 ||
        info.start >= info.end || info.end > data_frames) return false;
    *result = info;
    return true;
}

static FILE *open_track(unsigned index, Wave *info)
{
    if (!index || index >= sizeof tracks / sizeof tracks[0]) return NULL;
    char path[128];
    snprintf(path, sizeof path, "%s/%s", music_directory, tracks[index]);
    FILE *file = fopen(path, "rb");
    if (file && (!inspect(file, info) || fseek(file, info->data, SEEK_SET))) {
        fclose(file);
        return NULL;
    }
    return file;
}

unsigned music_scan(const char *directory)
{
    music_directory = directory;
    unsigned mask = 1;
    for (unsigned index = 1; index < MUSIC_COUNT; ++index) {
        Wave info;
        FILE *file = open_track(index, &info);
        if (file) {
            fclose(file);
            mask |= 1u << index;
        }
    }
    return mask;
}

bool music_init(void)
{
    pcm = linearAlloc(sizeof *pcm * BLOCKS);
    if (!pcm) return false;
    ndspChnReset(CHANNEL);
    ndspChnSetInterp(CHANNEL, NDSP_INTERP_LINEAR);
    ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    float mix[12] = {0.66f, 0.66f};
    ndspChnSetMix(CHANNEL, mix);
    for (unsigned i = 0; i < BLOCKS; ++i) {
        buffers[i].data_pcm16 = pcm[i];
        buffers[i].nsamples = FRAMES;
    }
    return true;
}

bool music_select(unsigned index)
{
    if (!pcm) return index == 0;
    Wave next;
    FILE *file = index ? open_track(index, &next) : NULL;
    if (index && !file) return false;

    ndspChnWaveBufClear(CHANNEL);
    if (stream) fclose(stream);
    stream = file;
    position = 0;
    if (stream) {
        wave = next;
        ndspChnSetRate(CHANNEL, wave.rate);
        music_update();
    }
    return !index || stream != NULL;
}

void music_update(void)
{
    if (!stream) return;
    for (unsigned i = 0; i < BLOCKS; ++i) {
        ndspWaveBuf *buffer = &buffers[i];
        if (buffer->status != NDSP_WBUF_FREE && buffer->status != NDSP_WBUF_DONE) continue;

        unsigned filled = 0;
        while (filled < FRAMES) {
            if (position == wave.end) {
                position = wave.start;
                if (fseek(stream, wave.data + 4L * position, SEEK_SET)) goto stream_error;
            }
            unsigned count = wave.end - position;
            if (count > FRAMES - filled) count = FRAMES - filled;
            if (fread(&pcm[i][filled * 2], 4, count, stream) != count) goto stream_error;
            filled += count;
            position += count;
        }
        DSP_FlushDataCache(pcm[i], sizeof pcm[i]);
        ndspChnWaveBufAdd(CHANNEL, buffer);
    }
    return;

stream_error:
    music_select(0);
}

void music_exit(void)
{
    if (!pcm) return;
    linearFree(pcm);
    pcm = NULL;
}
