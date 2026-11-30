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

typedef
void
(*CmWatchFunc)(
    const char* ipv4_addr,
    guint32 ipv4_prefix_len,
    const char* ipv4_gateway,
    guint32 dns_count,
    const char* dns_servers,
    void* user_data);

/* NULL without a system bus. ConnMan need not be running yet. */
CmWatch*
cm_watch_new(
    const char* ifname,
    CmWatchFunc func,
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
