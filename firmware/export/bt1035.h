/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifndef __BT1035_H__
#define __BT1035_H__

#include <stdbool.h>
#include "gcc_extensions.h"

/* Feasycom FSC-BT1035 A2DP source on the dock UART, 115200 8N1. */

#define BT_MAX_DEVS 16
#define BT_PAGING 2     /* +A2DPSTAT while connecting */
#define BT_CONNECTED 3  /* +A2DPSTAT of a link that is up */

struct bt_dev
{
    char mac[13];
    char name[32];
    int rssi;
};

void bt_serial_power(bool on);  /* dock UART follows accessory power */
void bt_getc(unsigned char c);  /* serial RX interrupt */
void bt_poll(void);             /* parse received lines, thread context */
void bt_power(bool on);         /* accessory supply setting */
void bt_set_volume(int volume); /* AT+ABSVOL, or volume on the line out */

/* Send one command and wait briefly for its reply; false if off or ERROR. */
bool bt_send(const char *fmt, ...) ATTRIBUTE_PRINTF(1, 2);
int bt_link(void);              /* last +A2DPSTAT */
const char *bt_peer(void);      /* connected device's name, or "" */
const char *bt_codec(void);     /* NULL until the module reports one */
void bt_list(bool paired);      /* refill the list from AT+PLIST or a scan */
int bt_list_get(const struct bt_dev **devs, bool *done);
bool bt_connect(const struct bt_dev *dev);
bool dbg_bt1035(void);

#endif /* __BT1035_H__ */
