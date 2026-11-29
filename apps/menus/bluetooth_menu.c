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
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "kernel.h"
#include "lang.h"
#include "action.h"
#include "settings.h"
#include "menu.h"
#include "list.h"
#include "splash.h"
#include "yesno.h"
#include "exported_menus.h"
#include "bt1035.h"

static bool bt_list_paired;

/* Everything but the power switch needs the module powered. */
static int bt_item_cb(int action, const struct menu_item_ex *this_item,
                      struct gui_synclist *this_list)
{
    (void)this_item;
    (void)this_list;
    if (action == ACTION_REQUEST_MENUITEM && !global_settings.accessory_supply)
        return ACTION_EXIT_MENUITEM;
    return action;
}

static int bt_refresh(void)
{
    bt_send("AT+A2DPSTAT");
    bt_send("AT+A2DPENC");
    return 0;
}

static char *bt_status_name(int selected_item, void *data,
                            char *buffer, size_t buffer_len)
{
    const char *peer = bt_peer();
    const char *codec = bt_codec();
    int link = bt_link();
    size_t n;

    (void)selected_item;
    (void)data;
    if (link < BT_CONNECTED)
        return str(link == BT_PAGING ? LANG_BT_CONNECTING :
                   LANG_BT_NOT_CONNECTED);
    snprintf(buffer, buffer_len, "%s%s%s", str(LANG_BT_CONNECTED),
             peer[0] ? ": " : "", peer);
    n = strlen(buffer);
    if (codec)
        snprintf(buffer + n, buffer_len - n, " (%s)", codec);
    return buffer;
}

/* Wait for the link to go up or down; false on timeout or cancel. */
static bool bt_wait_link(bool up, int timeout)
{
    long end = current_tick + timeout;
    bool paging = false;

    while ((bt_link() >= BT_CONNECTED) != up)
    {
        /* Falling back from paging to standby means the connect failed. */
        if (bt_link() == BT_PAGING)
            paging = true;
        else if (paging)
            return false;
        if (TIME_AFTER(current_tick, end) || action_userabort(HZ/10))
            return false;
    }
    return true;
}

static void bt_connect_to(const struct bt_dev *dev)
{
    bool ok;

    splash(0, ID2P(LANG_BT_CONNECTING));
    /* The module streams to one device, so let the current one go first. */
    ok = bt_link() < BT_CONNECTED ||
         (bt_send("AT+DSCA") && bt_wait_link(false, 5*HZ));
    if (!ok || !bt_connect(dev) || !bt_wait_link(true, 20*HZ))
        splash(2*HZ, ID2P(LANG_BT_CONNECT_FAILED));
}

/* One row per device, then one that says whether more may come. */
static int bt_rows(void)
{
    const struct bt_dev *devs;
    bool done;
    int n = bt_list_get(&devs, &done);

    return (done && n) ? n : n + 1;
}

static const char *bt_dev_name(int selected_item, void *data,
                               char *buffer, size_t buffer_len)
{
    const struct bt_dev *devs;
    bool done;
    int n = bt_list_get(&devs, &done);

    (void)data;
    (void)buffer;
    (void)buffer_len;
    if (selected_item >= n)
        return str(done ? LANG_BT_NO_DEVICES : LANG_BT_SEARCHING);
    return devs[selected_item].name[0] ? devs[selected_item].name :
           devs[selected_item].mac;
}

static int bt_list_cb(int action, struct gui_synclist *lists)
{
    const struct bt_dev *devs;
    bool done;
    int n = bt_list_get(&devs, &done);
    int sel = gui_synclist_get_sel_pos(lists);
    char buf[48];

    if (action == SYS_BT_RX || action == ACTION_NONE)
    {
        bt_poll();
        action = ACTION_REDRAW;
    }
    else if (action == ACTION_STD_OK && sel >= n)
        action = ACTION_NONE;
    else if (action == ACTION_STD_CONTEXT && bt_list_paired && sel < n)
    {
        snprintf(buf, sizeof(buf), str(LANG_BT_FORGET),
                 bt_dev_name(sel, NULL, NULL, 0));
        if (yesno_pop(buf) && bt_send("AT+PLIST=%s", devs[sel].mac))
            bt_list(true);
        action = ACTION_REDRAW;
    }

    gui_synclist_set_nb_items(lists, bt_rows());
    if (sel >= bt_rows())
        gui_synclist_select_item(lists, bt_rows() - 1);
    return action;
}

static void bt_pick(bool paired)
{
    struct simplelist_info info;
    const struct bt_dev *devs;
    bool done;

    bt_list_paired = paired;
    bt_list(paired);
    simplelist_info_init(&info, str(paired ? LANG_BT_PAIRED : LANG_BT_PAIR_NEW),
                         bt_rows(), NULL);
    info.get_name = bt_dev_name;
    info.action_callback = bt_list_cb;
    info.timeout = HZ;
    if (simplelist_show_list(&info))
        return;
    /* A module still scanning can't connect. */
    if (!paired)
        bt_send("AT+SCAN=0");
    if (info.selection >= 0 && info.selection < bt_list_get(&devs, &done))
        bt_connect_to(&devs[info.selection]);
}

static int bt_pair_new(void)
{
    bt_pick(false);
    return 0;
}

static int bt_paired(void)
{
    bt_pick(true);
    return 0;
}

static int bt_disconnect(void)
{
    bt_send("AT+DSCA");
    return 0;
}

static int bt_forget_all(void)
{
    if (yesno_pop_confirm(str(LANG_BT_FORGET_ALL)))
        bt_send("AT+PLIST=0");
    return 0;
}

static int bt_menu_cb(int action, const struct menu_item_ex *this_item,
                      struct gui_synclist *this_list)
{
    static long next_refresh;

    (void)this_item;
    (void)this_list;
    /* The menu calls this more than once on the way in. */
    if (action == ACTION_ENTER_MENUITEM &&
        TIME_AFTER(current_tick, next_refresh))
    {
        next_refresh = current_tick + HZ;
        bt_refresh();
    }
    else if (action == SYS_BT_RX)
        return ACTION_REDRAW; /* the status line may have changed */
    return action;
}

MENUITEM_SETTING(bt_power_item, &global_settings.accessory_supply, NULL);
MENUITEM_FUNCTION_DYNTEXT(bt_status_item, 0, bt_refresh, bt_status_name,
                          NULL, NULL, bt_item_cb, Icon_NOICON);
MENUITEM_FUNCTION(bt_pair_item, 0, ID2P(LANG_BT_PAIR_NEW), bt_pair_new,
                  bt_item_cb, Icon_NOICON);
MENUITEM_FUNCTION(bt_paired_item, 0, ID2P(LANG_BT_PAIRED), bt_paired,
                  bt_item_cb, Icon_NOICON);
MENUITEM_FUNCTION(bt_disconnect_item, 0, ID2P(LANG_BT_DISCONNECT),
                  bt_disconnect, bt_item_cb, Icon_NOICON);
MENUITEM_FUNCTION(bt_forget_all_item, 0, ID2P(LANG_BT_FORGET_ALL),
                  bt_forget_all, bt_item_cb, Icon_NOICON);
MAKE_MENU(bluetooth_menu, ID2P(LANG_BLUETOOTH), bt_menu_cb, Icon_Audio,
          &bt_power_item, &bt_status_item, &bt_pair_item, &bt_paired_item,
          &bt_disconnect_item, &bt_forget_all_item);
