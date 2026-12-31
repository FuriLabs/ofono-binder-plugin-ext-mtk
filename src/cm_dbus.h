/*
 *  oFono - Open Source Telephony - binder based adaptation MTK plugin
 *
 *  Copyright (C) 2026 Herman van Hazendonk <github.com@herrie.org>
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License version 2 as
 *  published by the Free Software Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 */

#ifndef CM_DBUS_H
#define CM_DBUS_H

#include <glib.h>

/*
 * Follows the IPv4 address, gateway and DNS servers of one interface
 * through ConnMan, for IMS over Wi-Fi. func gets NULL and 0 once there is
 * no address, and is never called after cm_watch_free().
 */
typedef struct cm_watch CmWatch;

/* The interface's IPv6 address, as mtk_util_ipv6_usable() has it */
typedef struct cm_ipv6 {
    const char* addr;
    guint prefix_len;
    const char* gateway;    /* "" if none */
} CmIpv6;

/*
 * Where the kernel lists its IPv6 routes. ConnMan has no IPv6 gateway
 * for an address that came from a router advertisement, so it's read
 * from here then. For the tests to point elsewhere.
 */
extern const char* cm_watch_ipv6_routes G_GNUC_INTERNAL;

typedef
void
(*CmWatchFunc)(
    const char* ipv4_addr,
    guint32 ipv4_prefix_len,
    const char* ipv4_gateway,
    const CmIpv6* ipv6,     /* NULL without a usable IPv6 address */
    guint32 dns_count,
    const char* dns_servers,
    void* user_data);

/*
 * The access point the interface is connected to, NULL if none. The
 * modem needs it before the address. Also sent on strength changes.
 */
typedef struct cm_wifi {
    const char* ssid;       /* "" for a hidden network */
    const char* bssid;      /* the access point's MAC address */
    guint mtu;
    const char* mac;        /* our own */
    guint strength;         /* the RSSI plus 120, as ConnMan has it */
} CmWifi;

typedef
void
(*CmWifiFunc)(
    const CmWifi* wifi,
    void* user_data);

/*
 * NULL without a system bus. ConnMan need not be running yet. wifi_func
 * may be NULL; when it isn't, it's told of a change before func is.
 */
CmWatch*
cm_watch_new(
    const char* ifname,
    CmWatchFunc func,
    CmWifiFunc wifi_func,
    void* user_data)
    G_GNUC_INTERNAL;

void
cm_watch_free(
    CmWatch* watch)
    G_GNUC_INTERNAL;

#endif /* CM_DBUS_H */

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
