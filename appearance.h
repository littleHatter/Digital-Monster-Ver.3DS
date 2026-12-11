/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef APPEARANCE_H
#define APPEARANCE_H
#include <stdint.h>
enum { BACKGROUND_COUNT = 6, FRAME_COUNT = 9, BRICKS_COUNT = 12, MUSIC_COUNT = 4 };
typedef struct { uint8_t background, frame, bricks, music; } Appearance;
#endif
