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
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "string-extra.h"
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "serial.h"
#include "settings.h"
#include "sound.h"
#include "misc.h"
#include "action.h"
#include "list.h"
#include "powermgmt.h"
#include "bt1035.h"

/* Command and event names are from Feasycom's BT1035 programming guide;
 * AT+ABSVOL, AT+MICGAIN=+/- and +CTVOLUP/DN are from their QCC command set. */

static struct
{
    char ver[40];
    char addr[13];
    char name[32];
    char peer[32];
    char result[8];
    int a2dp;
    int avrcp;
    int codec;
    int micgain;
    int absvol;
    bool absvol_wait;   /* the next OK or ERROR answers the AT+ABSVOL probe */
    bool absvol_ok;     /* the module took AT+ABSVOL on this link */
    bool absvol_bad;    /* it refused, so the line out carries the volume */
    int pending;        /* commands still owed an OK or ERROR */
    long sent_tick;
    int ndevs;
    bool devs_done;     /* +SCAN=E or +PLIST=E ended the list */
    long devs_end;      /* or give up waiting for it then */
    struct bt_dev devs[BT_MAX_DEVS];
} bt;

static unsigned char rx_buf[512];
static volatile unsigned int rx_wr, rx_rd;

void bt_getc(unsigned char c)
{
    static long last_post;
    bool was_empty = rx_wr == rx_rd;

    if (rx_wr - rx_rd >= sizeof(rx_buf))
        return;
    rx_buf[rx_wr++ % sizeof(rx_buf)] = c;

    /* Post again now and then, in case a screen dropped the last event. */
    if (was_empty || (c == '\n' && TIME_AFTER(current_tick, last_post + HZ/2)))
    {
        last_post = current_tick;
        button_queue_post(SYS_BT_RX, 0);
    }
}

/* A reply more than a second late is lost, and so is an unanswered probe. */
static void bt_expire(void)
{
    if (bt.pending && TIME_AFTER(current_tick, bt.sent_tick + HZ))
    {
        bt.pending = 0;
        if (bt.absvol_wait)
        {
            bt.absvol_wait = false;
            bt.absvol_bad = true;
        }
    }
}

static bool bt_cmd(const char *fmt, ...)
{
    char buf[48];
    va_list ap;

    /* The module is powered from the accessory supply on pad 18. */
    if (!global_settings.accessory_supply)
    {
        bt.pending = 0;
        bt.absvol_wait = false;
        return false;
    }
    bt_expire();

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    serial_tx((const unsigned char *)buf);
    serial_tx((const unsigned char *)"\n");
    bt.pending++;
    bt.sent_tick = current_tick;
    return true;
}

static const char *bt_arg(const char *line, const char *key)
{
    size_t n = strlen(key);
    return strncmp(line, key, n) ? NULL : line + n;
}

static const char *bt_skip(const char *s, int fields)
{
    while (s && fields--)
    {
        s = strchr(s, ',');
        if (s)
            s++;
    }
    return s;
}

static void bt_add_dev(const char *mac, const char *name, int len, int rssi)
{
    struct bt_dev *d;

    if (!mac)
        return;
    /* An inquiry can report the same device more than once. */
    for (int i = 0; i < bt.ndevs; i++)
    {
        if (!strncmp(bt.devs[i].mac, mac, sizeof(bt.devs[i].mac) - 1))
        {
            bt.devs[i].rssi = rssi;
            return;
        }
    }
    if (bt.ndevs >= BT_MAX_DEVS)
        return;
    if (len < 0 || len >= (int)sizeof(d->name))
        len = sizeof(d->name) - 1;
    d = &bt.devs[bt.ndevs++];
    strlcpy(d->mac, mac, sizeof(d->mac));
    strlcpy(d->name, name, len + 1);
    d->rssi = rssi;
}

static void bt_parse(const char *line)
{
    const char *p, *q;

    if ((p = bt_arg(line, "+VER=")))
        strlcpy(bt.ver, p, sizeof(bt.ver));
    else if ((p = bt_arg(line, "+ADDR=")))
        strlcpy(bt.addr, p, sizeof(bt.addr));
    else if ((p = bt_arg(line, "+NAME=")))
        strlcpy(bt.name, p, sizeof(bt.name));
    else if ((p = bt_arg(line, "+A2DPSTAT=")))
    {
        int state = atoi(p);
        /* The module defaults to USB input, so select line-in on connect. */
        if (state >= BT_CONNECTED && bt.a2dp < BT_CONNECTED)
            bt_cmd("AT+AUXCFG=1");
        if (state < BT_PAGING)
        {
            bt.peer[0] = '\0';
            bt.codec = 0;
        }
        bt.a2dp = state;
    }
    else if ((p = bt_arg(line, "+A2DPENC=")))
        bt.codec = atoi(p);
    else if ((p = bt_arg(line, "+AVRCPSTAT=")))
    {
        /* Every AVRCP report starts AT+ABSVOL over, from the line out. */
        bt.avrcp = atoi(p);
        bt.absvol_wait = bt.absvol_ok = bt.absvol_bad = false;
        setvol();
    }
    else if ((p = bt_arg(line, "+MICGAIN=")))
        bt.micgain = atoi(p);
    else if (!strcmp(line, "+CTVOLUP"))
        adjust_volume(1);
    else if (!strcmp(line, "+CTVOLDN"))
        adjust_volume(-1);
    else if ((p = bt_arg(line, "+A2DPDEV=")))
    {
        q = bt_skip(p, 1);
        strlcpy(bt.peer, q ? q : p, sizeof(bt.peer));
    }
    else if (!strcmp(line, "+SCAN=E") || !strcmp(line, "+PLIST=E"))
        bt.devs_done = true;
    else if ((p = bt_arg(line, "+SCAN=")))
    {
        /* index,type,MAC,RSSI,name length,name,class */
        const char *mac = bt_skip(p, 2);
        const char *rssi = bt_skip(mac, 1);
        const char *len = bt_skip(rssi, 1);
        const char *name = bt_skip(len, 1);
        if (name)
            bt_add_dev(mac, name, atoi(len), atoi(rssi));
    }
    else if ((p = bt_arg(line, "+PLIST=")))
    {
        /* index,MAC,name */
        const char *mac = bt_skip(p, 1);
        const char *name = bt_skip(mac, 1);
        bt_add_dev(mac, name ? name : "", name ? (int)strlen(name) : 0, 0);
    }
    else if (!strcmp(line, "OK") || !strcmp(line, "ERROR"))
    {
        strlcpy(bt.result, line, sizeof(bt.result));
        if (bt.pending)
            bt.pending--;
        if (bt.absvol_wait)
        {
            bt.absvol_wait = false;
            bt.absvol_ok = line[0] == 'O';
            bt.absvol_bad = !bt.absvol_ok;
            sound_set_lineout_follows_volume(!bt.absvol_ok);
        }
        else if (!bt.pending && bt.avrcp == 3 && !bt.absvol_ok &&
                 !bt.absvol_bad)
            setvol(); /* the module is idle now, so probe AT+ABSVOL */
    }
}

void bt_poll(void)
{
    static char line[96];
    static int len;

    while (rx_rd != rx_wr)
    {
        char c = rx_buf[rx_rd++ % sizeof(rx_buf)];

        if (c == '\r' || c == '\n')
        {
            line[len] = '\0';
            if (len)
                bt_parse(line);
            len = 0;
        }
        else if (len < (int)sizeof(line) - 1)
            line[len++] = c;
    }
}

void bt_set_volume(int volume)
{
    const int min = sound_min(SOUND_VOLUME);
    const int max = sound_max(SOUND_VOLUME);

    bt.absvol = (volume - min) * 127 / (max - min);
    bt_expire();
    if (bt.avrcp == 3 && !bt.absvol_bad)
    {
        /* Probe only when no other reply is due, so OK/ERROR is its own. */
        bool probe = !bt.absvol_ok && !bt.pending;
        if ((bt.absvol_ok || probe) && bt_cmd("AT+ABSVOL=%d", bt.absvol))
            bt.absvol_wait = probe;
    }
    /* Until the module answers OK, the line out keeps carrying the volume. */
    sound_set_lineout_follows_volume(!bt.absvol_ok);
}

void bt_power(bool on)
{
    accessory_supply_set(on);
    /* A module without power has no link, and boots afresh. */
    if (!on)
    {
        memset(&bt, 0, sizeof(bt));
        sound_set_lineout_follows_volume(true);
    }
}

bool bt_send(const char *fmt, ...)
{
    char buf[48];
    va_list ap;
    long end = current_tick + HZ/2;

    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    bt.result[0] = '\0';
    if (!bt_cmd("%s", buf))
        return false;
    while (!bt.result[0] && TIME_BEFORE(current_tick, end))
    {
        sleep(1);
        bt_poll();
    }
    /* Some commands answer late or not at all, so only ERROR fails. */
    return strcmp(bt.result, "ERROR") != 0;
}

int bt_link(void)
{
    return bt.a2dp;
}

const char *bt_peer(void)
{
    return bt.peer;
}

const char *bt_codec(void)
{
    static const char * const names[] =
    {
        NULL, "SBC", "aptX", "aptX HD", "aptX LL", "aptX Adaptive",
    };
    return (bt.codec > 0 && bt.codec < (int)ARRAYLEN(names)) ?
           names[bt.codec] : NULL;
}

void bt_list(bool paired)
{
    bt.ndevs = 0;
    bt.devs_done = false;
    bt.devs_end = current_tick + (paired ? 3 : 30) * HZ;
    bt_send(paired ? "AT+PLIST" : "AT+SCAN=1");
}

int bt_list_get(const struct bt_dev **devs, bool *done)
{
    *devs = bt.devs;
    *done = bt.devs_done || TIME_AFTER(current_tick, bt.devs_end);
    return bt.ndevs;
}

bool bt_connect(const struct bt_dev *dev)
{
    if (!bt_send("AT+A2DPCONN=%s", dev->mac))
        return false;
    /* +A2DPDEV names the device too, if this module version sends it. */
    strlcpy(bt.peer, dev->name[0] ? dev->name : dev->mac, sizeof(bt.peer));
    return true;
}

/* Debug screen: read the module's state and drive it by hand. */

static const char * const bt_info_cmds[] =
{
    "AT+VER", "AT+ADDR", "AT+NAME", "AT+A2DPSTAT", "AT+AVRCPSTAT",
    "AT+A2DPENC", "AT+MICGAIN",
};

static const struct
{
    const char *label;
    const char *cmd;
    bool lists_devs;
} bt_actions[] =
{
    { "Refresh info",   NULL,           false },
    { "Scan",           "AT+SCAN=1",    true  },
    { "Paired devices", "AT+PLIST",     true  },
    { "Reconnect last", "AT+A2DPCONN",  false },
    { "Disconnect",     "AT+DSCA",      false },
    { "Forget all",     "AT+PLIST=0",   false },
    { "Input: line-in", "AT+AUXCFG=1",  false },
    { "Line-in gain +", "AT+MICGAIN=+", false },
    { "Line-in gain -", "AT+MICGAIN=-", false },
    { "Reboot module",  "AT+REBOOT",    false },
};

static const char *bt_state(int s)
{
    static const char * const names[] =
    {
        "n/a", "standby", "connecting", "connected", "streaming", "paused",
    };
    return (s >= 0 && s < (int)ARRAYLEN(names)) ? names[s] : "?";
}

static void bt_dbg_select(int sel)
{
    int nact = ARRAYLEN(bt_actions);

    if (sel >= 0 && sel < nact)
    {
        if (!bt_actions[sel].cmd)
        {
            for (int i = 0; i < (int)ARRAYLEN(bt_info_cmds); i++)
                bt_send("%s", bt_info_cmds[i]);
            return;
        }
        if (bt_actions[sel].lists_devs)
            bt.ndevs = 0;
        bt_send("%s", bt_actions[sel].cmd);
    }
    else if (sel >= nact && sel - nact < bt.ndevs)
        bt_connect(&bt.devs[sel - nact]);
}

static int bt_dbg_cb(int action, struct gui_synclist *lists)
{
    static int first_action;
    const char *codec;

    if (action == ACTION_STD_OK)
    {
        bt_dbg_select(gui_synclist_get_sel_pos(lists) - first_action);
        action = ACTION_REDRAW;
    }
    bt_poll();
    codec = bt_codec();

    simplelist_reset_lines();
    simplelist_addline("Power: %s", global_settings.accessory_supply ?
                       "on" : "off (Settings > Bluetooth)");
    simplelist_addline("Ver: %s", bt.ver);
    simplelist_addline("Addr: %s", bt.addr);
    simplelist_addline("Name: %s", bt.name);
    simplelist_addline("A2DP: %s  AVRCP: %s", bt_state(bt.a2dp),
                       bt_state(bt.avrcp));
    simplelist_addline("Peer: %s", bt.peer);
    simplelist_addline("Codec: %s  Line-in gain: %d/15", codec ? codec : "?",
                       bt.micgain);
    if (bt.absvol_ok)
        simplelist_addline("Volume: headphones %d/127", bt.absvol);
    else
        simplelist_addline("Volume: line out%s", bt.absvol_bad ?
                           " (ABSVOL refused)" : "");
    simplelist_addline("Last reply: %s", bt.result);

    first_action = simplelist_get_line_count();
    for (int i = 0; i < (int)ARRAYLEN(bt_actions); i++)
        simplelist_addline("> %s", bt_actions[i].label);
    for (int i = 0; i < bt.ndevs; i++)
        simplelist_addline("> Connect %s %d", bt.devs[i].name[0] ?
                           bt.devs[i].name : bt.devs[i].mac, bt.devs[i].rssi);

    if (action == ACTION_NONE)
        action = ACTION_REDRAW;
    return action;
}

bool dbg_bt1035(void)
{
    struct simplelist_info info;

    simplelist_info_init(&info, "BT1035", 0, NULL);
    info.scroll_all = true;
    info.timeout = HZ/10;
    info.action_callback = bt_dbg_cb;
    return simplelist_show_list(&info);
}
