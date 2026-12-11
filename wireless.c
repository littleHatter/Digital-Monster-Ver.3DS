/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "wireless.h"
#include "emulator.h"
#include <3ds.h>
#include <stdlib.h>
#include <string.h>

enum { EDGE_COUNT = 36, CHANNEL = 1, READY = 255, ACK = 4 };
static const uint32_t app_id = 0x444d4254;
static const char passphrase[] = "DigitalMonster3DS";
typedef struct {
    uint8_t magic[3], sequence;
    uint16_t offsets[EDGE_COUNT]; /* 4-us units, native little endian on 3DS */
} Packet;

static udsBindContext binding;
static bool host, open, wire_enabled, received_any, have_outgoing, result_seen;
static Packet outgoing;
static uint8_t snapshot[EMULATOR_STATE_CAPACITY];
static uint8_t scan_buffer[0x4000] __attribute__((aligned(4)));
static unsigned count, next_sequence;
static uint16_t peer;
static uint32_t first_edge, in_start, in_end, press_time, captured[EDGE_COUNT], wave[EDGE_COUNT];
static uint64_t last_progress, last_send;
static WirelessStatus status;

static uint64_t now_ms(void) { return osGetTime(); }

bool wireless_open(bool hosting)
{
    if (R_FAILED(udsInit(0x4000, NULL))) return false;
    host = hosting;
    udsNetworkStruct network;
    Result result;
    if (host) {
        udsGenerateDefaultNetworkStruct(&network, app_id, 0, 2);
        result = udsCreateNetwork(&network, passphrase, sizeof passphrase, &binding,
                                  CHANNEL, UDS_DEFAULT_RECVBUFSIZE);
    } else {
        udsNetworkScanInfo *networks = NULL;
        size_t found = 0;
        result = udsScanBeacons(scan_buffer, sizeof scan_buffer, &networks, &found,
                                app_id, 0, NULL, false);
        if (R_SUCCEEDED(result) && found)
            result = udsConnectNetwork(&networks[0].network, passphrase, sizeof passphrase,
                                       &binding, UDS_BROADCAST_NETWORKNODEID, UDSCONTYPE_Client,
                                       CHANNEL, UDS_DEFAULT_RECVBUFSIZE);
        else
            result = -1;
        free(networks);
    }
    if (R_FAILED(result)) {
        udsExit();
        return false;
    }

    emulator_buttons(0);
    emulator_snapshot(snapshot);
    open = true;
    wire_enabled = received_any = have_outgoing = result_seen = false;
    count = next_sequence = in_end = 0;
    peer = host ? 0 : UDS_HOST_NETWORKNODEID;
    last_progress = now_ms();
    last_send = 0;
    status = WIRELESS_WAIT;
    return true;
}

void wireless_close(bool rollback)
{
    if (!open) return;
    wire_enabled = false;
    emulator_buttons(0);
    if (rollback && received_any) emulator_restore(snapshot);
    udsUnbind(&binding);
    if (host) udsDestroyNetwork();
    else udsDisconnectNetwork();
    udsExit();
    open = false;
}

bool wireless_wire_enabled(void) { return wire_enabled; }

bool wireless_line(uint32_t now)
{
    if (!in_end || (int32_t)(now - in_start) < 0 || (int32_t)(now - in_end) >= 0)
        return false;
    unsigned i = 1;
    while ((int32_t)(now - wave[i]) >= 0) ++i;
    return (i & 1) != 0;
}

void wireless_edge(bool low, uint32_t now)
{
    if (count == EDGE_COUNT || low != !(count & 1)) return;
    if (!count) first_edge = now;
    captured[count++] = now - first_edge;
}

static void send_pending(void)
{
    uint64_t now = now_ms();
    if (now - last_send < 50) return;
    if (have_outgoing) {
        udsSendTo(peer, CHANNEL, UDS_SENDFLAG_Default,
                  &outgoing, sizeof outgoing);
    } else if (!host && status == WIRELESS_WAIT) {
        const Packet ready = {{'D', 'M', 'W'}, READY, {0}};
        udsSendTo(UDS_HOST_NETWORKNODEID, CHANNEL, UDS_SENDFLAG_Default, &ready, sizeof ready);
    }
    last_send = now;
}

static bool replay(const Packet *packet)
{
    if (packet->offsets[0] || packet->offsets[EDGE_COUNT-1] < 25000 ||
        packet->offsets[EDGE_COUNT-1] > 45000) return false;
    for (unsigned i = 1; i < EDGE_COUNT; ++i)
        if (packet->offsets[i] <= packet->offsets[i-1]) return false;
    in_start = emulator_time() + 18000;
    for (unsigned i = 0; i < EDGE_COUNT; ++i)
        wave[i] = in_start + 4u * packet->offsets[i];
    in_end = wave[EDGE_COUNT-1];
    return true;
}

static void receive(void)
{
    for (unsigned i = 0; i < 8; ++i) {
        Packet packet;
        size_t length;
        uint16_t sender;
        if (R_FAILED(udsPullPacket(&binding, &packet, sizeof packet, &length, &sender)) || !length)
            return;
        if (length != sizeof packet || !sender || (peer && sender != peer) ||
            memcmp(packet.magic, "DMW", 3)) continue;
        if (host && status == WIRELESS_WAIT && packet.sequence == READY) {
            peer = sender;
            status = WIRELESS_LINK;
            wire_enabled = received_any = true;
            press_time = emulator_time();
            emulator_buttons(2);
            last_progress = now_ms();
        } else if (packet.sequence == next_sequence && next_sequence < ACK &&
                   (next_sequence & 1) == host && replay(&packet)) {
            status = WIRELESS_LINK;
            wire_enabled = received_any = true;
            ++next_sequence;
            have_outgoing = false;
            last_progress = now_ms();
            if (next_sequence == ACK) {
                outgoing = (Packet){{'D', 'M', 'W'}, ACK, {0}};
                have_outgoing = true;
                status = WIRELESS_BATTLE;
            }
        } else if (!host && next_sequence == ACK && packet.sequence == ACK) {
            have_outgoing = false;
            status = WIRELESS_BATTLE;
            last_progress = now_ms();
        }
    }
}

WirelessStatus wireless_tick(uint32_t budget_us)
{
    if (!open) return WIRELESS_ERROR;
    receive();
    send_pending();
    uint64_t waiting_ms = now_ms() - last_progress;
    if ((status == WIRELESS_WAIT && waiting_ms > 30000) ||
        (status == WIRELESS_LINK && waiting_ms > 12000)) return WIRELESS_ERROR;
    if (status == WIRELESS_WAIT) return status;

    /* A sender's clock waits for the peer's complete waveform. Packet
       jitter therefore cannot stretch or shorten individual wire pulses. */
    uint32_t end = emulator_time() + budget_us;
    while ((int32_t)(end - emulator_time()) > 0) {
        if (status == WIRELESS_LINK && ((next_sequence & 1) == host || next_sequence == ACK))
            break;
        uint32_t now = emulator_time();
        if (host && now - press_time >= 120000) emulator_buttons(0);
        uint32_t slice = end - now;
        if (status == WIRELESS_LINK && slice > 100) slice = 100;
        if (!emulator_run_until(now + slice)) return WIRELESS_ERROR;
        if (status == WIRELESS_LINK && count == EDGE_COUNT) {
            outgoing = (Packet){{'D', 'M', 'W'}, next_sequence++, {0}};
            for (unsigned i = 0; i < EDGE_COUNT; ++i)
                outgoing.offsets[i] = (captured[i] + 2) / 4;
            count = 0;
            last_progress = now_ms();
            have_outgoing = true;
            last_send = 0;
            send_pending();
        }
    }
    if (status == WIRELESS_BATTLE) {
        unsigned step = emulator_battle_step();
        if (step == 7) result_seen = true;
        if (result_seen && step != 7) return WIRELESS_DONE;
        if (now_ms() - last_progress > 60000) return WIRELESS_ERROR;
    }
    return status;
}
