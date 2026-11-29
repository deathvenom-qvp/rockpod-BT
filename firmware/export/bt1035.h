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

/* Feasycom FSC-BT1035 A2DP source on the dock UART, 115200 8N1. */
void bt_serial_power(bool on);  /* dock UART follows accessory power */
void bt_getc(unsigned char c);  /* serial RX interrupt */
void bt_poll(void);             /* parse received lines, thread context */
void bt_set_volume(int volume); /* AT+ABSVOL, or volume on the line out */
bool dbg_bt1035(void);

#endif /* __BT1035_H__ */
