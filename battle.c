/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "battle.h"

/* Original V-pet prong timings in virtual microseconds. The wire sends
   the least-significant bit first, including the complement nibbles. */
enum {
    LEAD_LOW = 50000, SYNC_HIGH = 2014, SYNC_LOW = 946,
    ZERO_HIGH = 1007, ZERO_LOW = 3265, ONE_HIGH = 2746, ONE_LOW = 1678,
    TURNAROUND = 1000, TIMEOUT = 1500000, MAX_EDGES = 36
};
static unsigned phase, received, count;
static bool local_low, pending_start;
static uint16_t word;
static unsigned opponent;
static bool connected, capturing;
static uint8_t captured_opening;
static uint32_t edge_at[MAX_EDGES], high_duration, last_edge, deadline;

void battle_clear(void)
{
    local_low = pending_start = connected = false;
    opponent = 0;
    capturing = false;
    captured_opening = 0;
    phase = received = count = 0;
}

void battle_capture(void)
{
    battle_clear();
    capturing = true;
}

uint8_t battle_captured_opening(void) { return captured_opening; }

void battle_choose(unsigned slot, unsigned boost)
{
    battle_clear();
    opponent = (boost << 4) | slot;
}

bool battle_connected(void) { return connected; }

static void reply(uint16_t data, uint32_t now)
{
    uint32_t time = now + TURNAROUND;
    count = 0;
    pending_start = true;
    edge_at[count++] = time;
    edge_at[count++] = time += LEAD_LOW;
    edge_at[count++] = time += SYNC_HIGH;
    edge_at[count++] = time += SYNC_LOW;
    for (unsigned bit = 0; bit < 16; ++bit) {
        bool one = (data >> bit) & 1;
        edge_at[count++] = time += one ? ONE_HIGH : ZERO_HIGH;
        edge_at[count++] = time += one ? ONE_LOW : ZERO_LOW;
    }
}

bool battle_line_low(uint32_t now)
{
    if (!count || (int32_t)(now - edge_at[0]) < 0) return false;
    if (pending_start) {
        /* Begin the preamble on the ROM's first listen after turnaround. */
        uint32_t delay = now - edge_at[0];
        if (delay > 125000) {
            count = 0;
            pending_start = false;
            return false;
        }
        for (unsigned i = 0; i < count; ++i) edge_at[i] += delay;
        pending_start = false;
    }
    if ((int32_t)(now - edge_at[count - 1]) >= 0) {
        count = 0;
        return false;
    }
    unsigned edge = 1;
    while ((int32_t)(now - edge_at[edge]) >= 0) ++edge;
    return (edge & 1) != 0;
}

void battle_edge(bool low, uint32_t now)
{
    if (!opponent && !capturing) return;
    if (phase && (int32_t)(now - deadline) >= 0) phase = 0;

    uint32_t duration = now - last_edge;
    last_edge = now;
    if (low) {
        high_duration = duration;
        local_low = true;
        return;
    }
    if (!local_low) return;
    local_low = false;

    if (duration >= 45000 && duration <= 80000) {
        received = 1; /* Preamble. */
        word = 0;
        return;
    }
    if (!received) return;
    /* Reject irregular pulse pairs before interpreting the payload. */
    if (high_duration < 650 || high_duration > 3900 ||
        duration < 600 || duration > 4600) {
        received = 0;
        return;
    }
    if (received >= 2 && high_duration > duration)
        word |= (uint16_t)(1u << (received - 2));
    if (++received != 18) return;
    received = 0;
    if (((word ^ (word >> 8)) & 0xff) != 0xff) return;

    unsigned field = word & 15;
    if (!phase) {
        unsigned boost = (word >> 4) & 15;
        /* Species slot and boost distinguish the opening battle packet
           from an outcome packet or a factory wire test. */
        if (field < 3 || field > 14 || boost > 4) return;
        if (capturing) {
            captured_opening = (uint8_t)word;
            capturing = false;
            return;
        }
        reply((uint16_t)(((opponent ^ 255) << 8) | opponent), now);
        connected = true;
        phase = 1;
        deadline = now + TIMEOUT;
    } else if (field == 1 || field == 2) {
        unsigned other = 3 - field;
        reply((uint16_t)(0xf000 | ((15 - other) << 8) | other), now);
        phase = 0;
    }
}
