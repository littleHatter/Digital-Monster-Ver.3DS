/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef AUDIO_3DS_H
#define AUDIO_3DS_H
#include <3ds.h>

Result audio_init(void);
void audio_clear(void);
void audio_mute_buzzer(bool mute);
void audio_button(void);
void audio_exit(void);
#endif
