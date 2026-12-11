/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef CHALLENGE_H
#define CHALLENGE_H
#include <stdbool.h>
#include <stdint.h>
#define CHALLENGE_ALPHABET "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"
enum { CHALLENGE_LENGTH = 6 };
bool challenge_encode(uint8_t opening, uint32_t salt, char code[CHALLENGE_LENGTH + 1]);
bool challenge_decode(const char *code, uint8_t *opening);
#endif
