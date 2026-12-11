/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "audio_3ds.h"
#include "buzzer.h"
#include "button_pcm.h"
#include <string.h>


enum {
    CHANNEL = 0, BUTTON_CHANNEL = 1, BUFFER_COUNT = 8, PREFILL_BLOCKS = 3
};
static bool buzzer_muted;
static ndspWaveBuf button;
static int16_t (*button_buffer)[2];
static ndspWaveBuf buffers[BUFFER_COUNT];
static int16_t (*pcm)[BUZZER_BLOCK * 2];

static void submit(const int16_t *samples)
{
    for (unsigned i = 0; i < BUFFER_COUNT; ++i) {
        ndspWaveBuf *buffer = &buffers[i];
        if (buffer->status != NDSP_WBUF_FREE && buffer->status != NDSP_WBUF_DONE)
            continue;
        for (unsigned frame = 0; frame < BUZZER_BLOCK; ++frame) {
            pcm[i][2 * frame] = samples[frame];
            pcm[i][2 * frame + 1] = samples[frame];
        }
        DSP_FlushDataCache(pcm[i], sizeof pcm[i]);
        ndspChnWaveBufAdd(CHANNEL, buffer);
        return;
    }
    /* Drop a block if playback falls behind. Never stall emulation. */
}

static void start_stream(void)
{
    static const int16_t silence[BUZZER_BLOCK];
    if (buzzer_muted) {
        buzzer_set_output(NULL);
        return;
    }
    for (unsigned i = 0; i < PREFILL_BLOCKS; ++i) submit(silence);
    buzzer_set_output(submit);
}

void audio_button(void)
{
    if (!button_buffer || button.status == NDSP_WBUF_PLAYING ||
        button.status == NDSP_WBUF_QUEUED) return;
    ndspChnWaveBufAdd(BUTTON_CHANNEL, &button);
}

Result audio_init(void)
{
    Result result = ndspInit();
    if (R_FAILED(result)) return result;
    pcm = linearAlloc(sizeof *pcm * BUFFER_COUNT);
    if (!pcm) {
        ndspExit();
        return -1;
    }

    float mix[12] = {1.0f, 1.0f};
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(CHANNEL);
    ndspChnSetInterp(CHANNEL, NDSP_INTERP_LINEAR);
    ndspChnSetRate(CHANNEL, BUZZER_RATE);
    ndspChnSetFormat(CHANNEL, NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetMix(CHANNEL, mix);
    for (unsigned i = 0; i < BUFFER_COUNT; ++i) {
        buffers[i].data_pcm16 = pcm[i];
        /* Counts stereo frames. */
        buffers[i].nsamples = BUZZER_BLOCK;
    }
    button_buffer = linearAlloc(sizeof button_pcm);
    if (button_buffer) {
        memcpy(button_buffer, button_pcm, sizeof button_pcm);
        DSP_FlushDataCache(button_buffer, sizeof button_pcm);
        button.data_pcm16 = &button_buffer[0][0];
        button.nsamples = sizeof button_pcm / sizeof *button_buffer;
        ndspChnReset(BUTTON_CHANNEL);
        ndspChnSetInterp(BUTTON_CHANNEL, NDSP_INTERP_LINEAR);
        ndspChnSetRate(BUTTON_CHANNEL, BUZZER_RATE);
        ndspChnSetFormat(BUTTON_CHANNEL, NDSP_FORMAT_STEREO_PCM16);
        ndspChnSetMix(BUTTON_CHANNEL, mix);
    }
    start_stream();
    return 0;
}

void audio_clear(void)
{
    if (!pcm) return;
    ndspChnWaveBufClear(BUTTON_CHANNEL);
    ndspChnWaveBufClear(CHANNEL);
    start_stream();
}

void audio_mute_buzzer(bool mute)
{
    if (buzzer_muted == mute) return;
    buzzer_muted = mute;
    if (!pcm) return;
    ndspChnWaveBufClear(CHANNEL);
    start_stream();
}

void audio_exit(void)
{
    if (!pcm) return;
    buzzer_set_output(NULL);
    ndspChnWaveBufClear(CHANNEL);
    ndspChnWaveBufClear(BUTTON_CHANNEL);
    ndspExit();
    if (button_buffer) linearFree(button_buffer);
    button_buffer = NULL;
    linearFree(pcm);
    pcm = NULL;
}
