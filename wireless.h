/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef WIRELESS_H
#define WIRELESS_H
#include <stdbool.h>
#include <stdint.h>

typedef enum { WIRELESS_WAIT, WIRELESS_LINK, WIRELESS_BATTLE, WIRELESS_DONE, WIRELESS_ERROR } WirelessStatus;
bool wireless_open(bool host);
WirelessStatus wireless_tick(uint32_t budget_us);
void wireless_close(bool rollback);
bool wireless_wire_enabled(void);
bool wireless_line(uint32_t now);
void wireless_edge(bool low, uint32_t now);
#endif
