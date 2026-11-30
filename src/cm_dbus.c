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

#include "cm_dbus.h"
#include "mtk_util.h"

#include <ofono/log.h>

#include <gio/gio.h>

#define CM_SERVICE "net.connman"
#define CM_MANAGER_PATH "/"
#define CM_MANAGER_INTERFACE "net.connman.Manager"
#define CM_SERVICE_INTERFACE "net.connman.Service"

/* GetServices in flight. Its watch is NULL once it's been superseded. */
typedef struct cm_watch_query {
    CmWatch* watch;
    GCancellable* cancel;
} CmWatchQuery;

struct cm_watch {
    GDBusConnection* bus;
    CmWatchQuery* query;
    char* ifname;
    char* owner;            /* ConnMan's unique name while it runs */
    guint name_watch;
    guint services_changed;
    guint property_changed;
    CmWatchFunc func;
    void* user_data;
    /* What the function was last told, all NULL and 0 before that */
    char* addr;
    guint32 prefix_len;
    char* gateway;
    guint32 dns_count;
    char* dns;
};

static
char*
cm_watch_dict_string(
    GVariant* dict,
    const char* key)
{
    char* value = NULL;

    if (dict) {
        g_variant_lookup(dict, key, "s", &value);
    }
    return value;
}

static
void
cm_watch_report(
    CmWatch* self,
    char* addr,
    guint32 prefix_len,
    char* gateway,
    char* dns,
    guint32 dns_count)
{
    /* Takes the strings */
    if (g_strcmp0(addr, self->addr) || prefix_len != self->prefix_len ||
        g_strcmp0(gateway, self->gateway) || g_strcmp0(dns, self->dns)) {
        g_free(self->addr);
        g_free(self->gateway);
        g_free(self->dns);
        self->addr = addr;
        self->prefix_len = prefix_len;
        self->gateway = gateway;
        self->dns = dns;
        self->dns_count = dns_count;
        DBG("%s: %s/%u gateway %s, dns %s", self->ifname,
            addr ? addr : "none", prefix_len, gateway ? gateway : "none",
            dns ? dns : "none");
        self->func(addr, prefix_len, gateway, dns_count, dns,
            self->user_data);
    } else {
        g_free(addr);
        g_free(gateway);
        g_free(dns);
    }
}

static
void
cm_watch_report_none(
    CmWatch* self)
{
    cm_watch_report(self, NULL, 0, NULL, NULL, 0);
}

/* Whether this is the connected service of our interface */
static
gboolean
cm_watch_is_ours(
    CmWatch* self,
    GVariant* props)
{
    GVariant* ethernet = g_variant_lookup_value(props, "Ethernet",
        G_VARIANT_TYPE_VARDICT);
    char* iface = cm_watch_dict_string(ethernet, "Interface");
    char* state = cm_watch_dict_string(props, "State");
    const gboolean ours = !g_strcmp0(iface, self->ifname) &&
        (!g_strcmp0(state, "ready") || !g_strcmp0(state, "online"));

    g_free(state);
    g_free(iface);
    if (ethernet) {
        g_variant_unref(ethernet);
    }
    return ours;
}

static
void
cm_watch_services(
    CmWatch* self,
    GVariant* services)
{
    GVariantIter iter;
    GVariant* props;

    /* ConnMan lists the services best first */
    g_variant_iter_init(&iter, services);
    while (g_variant_iter_next(&iter, "(&o@a{sv})", NULL, &props)) {
        if (cm_watch_is_ours(self, props)) {
            GVariant* ipv4 = g_variant_lookup_value(props, "IPv4",
                G_VARIANT_TYPE_VARDICT);
            GVariant* ns = g_variant_lookup_value(props, "Nameservers",
                G_VARIANT_TYPE_STRING_ARRAY);
            char* addr = cm_watch_dict_string(ipv4, "Address");

            if (addr) {
                char* netmask = cm_watch_dict_string(ipv4, "Netmask");
                guint32 dns_count = 0;
                char* dns = mtk_util_dns_servers(ns, &dns_count);

                cm_watch_report(self, addr,
                    mtk_util_ipv4_prefix_len(netmask),
                    cm_watch_dict_string(ipv4, "Gateway"), dns, dns_count);
                g_free(netmask);
            }
            if (ns) {
                g_variant_unref(ns);
            }
            if (ipv4) {
                g_variant_unref(ipv4);
            }
            g_variant_unref(props);
            if (addr) {
                return;
            }
        } else {
            g_variant_unref(props);
        }
    }

    /* Not connected, or no IPv4 address yet */
    cm_watch_report_none(self);
}

static
void
cm_watch_services_reply(
    GObject* bus,
    GAsyncResult* result,
    gpointer user_data)
{
    CmWatchQuery* query = user_data;
    CmWatch* self = query->watch;
    GError* error = NULL;
    GVariant* reply = g_dbus_connection_call_finish(G_DBUS_CONNECTION(bus),
        result, &error);

    /* A cancelled query's reply can still come: only the current one counts */
    if (self) {
        self->query = NULL;
        if (reply) {
            GVariant* services = g_variant_get_child_value(reply, 0);

            cm_watch_services(self, services);
            g_variant_unref(services);
        } else {
            DBG("GetServices: %s", error->message);
        }
    }
    if (reply) {
        g_variant_unref(reply);
    } else {
        g_error_free(error);
    }
    g_object_unref(query->cancel);
    g_free(query);
}

static
void
cm_watch_cancel_query(
    CmWatch* self)
{
    CmWatchQuery* query = self->query;

    /* The reply still comes, and frees the query */
    if (query) {
        self->query = NULL;
        query->watch = NULL;
        g_cancellable_cancel(query->cancel);
    }
}

static
void
cm_watch_query(
    CmWatch* self)
{
    /* The newest answer wins, an older one is of no use */
    CmWatchQuery* query = g_new(CmWatchQuery, 1);

    cm_watch_cancel_query(self);
    query->watch = self;
    query->cancel = g_cancellable_new();
    self->query = query;
    g_dbus_connection_call(self->bus, self->owner, CM_MANAGER_PATH,
        CM_MANAGER_INTERFACE, "GetServices", NULL,
        G_VARIANT_TYPE("(a(oa{sv}))"), G_DBUS_CALL_FLAGS_NONE, -1,
        query->cancel, cm_watch_services_reply, query);
}

static
void
cm_watch_services_changed(
    GDBusConnection* bus,
    const char* sender,
    const char* path,
    const char* iface,
    const char* signal,
    GVariant* args,
    gpointer user_data)
{
    CmWatch* self = user_data;

    if (self->owner && !g_strcmp0(sender, self->owner)) {
        cm_watch_query(self);
    }
}

static
void
cm_watch_property_changed(
    GDBusConnection* bus,
    const char* sender,
    const char* path,
    const char* iface,
    const char* signal,
    GVariant* args,
    gpointer user_data)
{
    CmWatch* self = user_data;
    const char* name;

    if (self->owner && !g_strcmp0(sender, self->owner) &&
        g_variant_is_of_type(args, G_VARIANT_TYPE("(sv)"))) {
        g_variant_get(args, "(&sv)", &name, NULL);
        /* Not the signal strength, which changes all the time */
        if (!g_strcmp0(name, "State") || !g_strcmp0(name, "IPv4") ||
            !g_strcmp0(name, "Nameservers") ||
            !g_strcmp0(name, "Ethernet")) {
            cm_watch_query(self);
        }
    }
}

static
void
cm_watch_appeared(
    GDBusConnection* bus,
    const char* name,
    const char* owner,
    gpointer user_data)
{
    CmWatch* self = user_data;

    DBG("%s is %s", name, owner);
    g_free(self->owner);
    self->owner = g_strdup(owner);
    cm_watch_query(self);
}

static
void
cm_watch_vanished(
    GDBusConnection* bus,
    const char* name,
    gpointer user_data)
{
    CmWatch* self = user_data;

    DBG("%s is not running", name);
    g_free(self->owner);
    self->owner = NULL;
    cm_watch_cancel_query(self);
    cm_watch_report_none(self);
}

CmWatch*
cm_watch_new(
    const char* ifname,
    CmWatchFunc func,
    void* user_data)
{
    GError* error = NULL;
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, &error);
    CmWatch* self;

    if (!bus) {
        DBG("no system bus: %s", error->message);
        g_error_free(error);
        return NULL;
    }

    self = g_new0(CmWatch, 1);
    self->bus = bus;
    self->ifname = g_strdup(ifname);
    self->func = func;
    self->user_data = user_data;

    /*
     * Any sender, as GLib before 2.80 doesn't follow the owner of a
     * well-known name; the handlers compare it with ConnMan's own.
     */
    self->services_changed = g_dbus_connection_signal_subscribe(bus, NULL,
        CM_MANAGER_INTERFACE, "ServicesChanged", CM_MANAGER_PATH, NULL,
        G_DBUS_SIGNAL_FLAGS_NONE, cm_watch_services_changed, self, NULL);
    self->property_changed = g_dbus_connection_signal_subscribe(bus, NULL,
        CM_SERVICE_INTERFACE, "PropertyChanged", NULL, NULL,
        G_DBUS_SIGNAL_FLAGS_NONE, cm_watch_property_changed, self, NULL);
    self->name_watch = g_bus_watch_name_on_connection(bus, CM_SERVICE,
        G_BUS_NAME_WATCHER_FLAGS_NONE, cm_watch_appeared, cm_watch_vanished,
        self, NULL);
    return self;
}

void
cm_watch_free(
    CmWatch* self)
{
    if (self) {
        /* None of these call back once they're gone */
        g_bus_unwatch_name(self->name_watch);
        g_dbus_connection_signal_unsubscribe(self->bus,
            self->services_changed);
        g_dbus_connection_signal_unsubscribe(self->bus,
            self->property_changed);
        cm_watch_cancel_query(self);
        g_object_unref(self->bus);
        g_free(self->ifname);
        g_free(self->owner);
        g_free(self->addr);
        g_free(self->gateway);
        g_free(self->dns);
        g_free(self);
    }
}

/*
 * Local Variables:
 * mode: C
 * c-basic-offset: 4
 * indent-tabs-mode: nil
 * End:
 */
