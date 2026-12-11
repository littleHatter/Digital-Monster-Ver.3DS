/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "challenge.h"
#include <string.h>

static const char alphabet[] = CHALLENGE_ALPHABET;
enum { CODE_MASK = 0x3fffffff };
_Static_assert(sizeof alphabet == 33, "Expected 32 symbols");

static bool valid_opening(uint8_t opening)
{
    unsigned slot = opening & 15;
    return slot >= 3 && slot <= 14 && (opening >> 4) <= 4;
}

static uint32_t checksum(uint32_t payload)
{
    uint32_t crc = 0x3ff;
    for (int bit = 19; bit >= 0; --bit) {
        bool feedback = ((crc >> 9) ^ (payload >> bit)) & 1;
        crc = (crc << 1) & 0x3ff;
        if (feedback) crc ^= 0x233;
    }
    return crc;
}

bool challenge_encode(uint8_t opening, uint32_t salt, char code[CHALLENGE_LENGTH + 1])
{
    if (!valid_opening(opening)) return false;
    uint32_t payload = ((salt & 0xfff) << 8) | opening;
    uint32_t value = (payload << 10) | checksum(payload);
    /* An invertible permutation obscures the fields without a secret key. */
    value = (value * 0x157f3d5bu + 0x291c407du) & CODE_MASK;
    for (unsigned i = CHALLENGE_LENGTH; i > 0; --i) {
        code[i - 1] = alphabet[value & 31];
        value >>= 5;
    }
    code[CHALLENGE_LENGTH] = '\0';
    return true;
}

bool challenge_decode(const char *code, uint8_t *opening)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < CHALLENGE_LENGTH; ++i) {
        char c = code[i];
        if (!c) return false;
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
        const char *symbol = strchr(alphabet, c);
        if (!symbol) return false;
        value = (value << 5) | (uint32_t)(symbol - alphabet);
    }
    if (code[CHALLENGE_LENGTH]) return false;
    value = ((value - 0x291c407du) * 0x0fc6aad3u) & CODE_MASK;
    uint32_t payload = value >> 10;
    if ((value & 0x3ff) != checksum(payload) || !valid_opening((uint8_t)payload))
        return false;
    *opening = (uint8_t)payload;
    return true;
}
